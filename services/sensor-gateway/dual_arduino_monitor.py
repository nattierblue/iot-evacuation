import socket
import sys
import serial
import threading
import time
import re
import csv
import os
from datetime import datetime

PORTS = ["/dev/ttyACM0", "/dev/ttyACM1"]
BAUD_RATE = 9600
TIMEOUT_SECONDS = 5
RECOVERY_SECONDS = 5
PRINT_INTERVAL = 1

PI3_HOST = "172.20.10.13"
PI3_PORT = 5000
SEND_INTERVAL = 1
PRINT_ONLY = "--print" in sys.argv

DEVICES = {
    "A": {"temp": "TP-01", "flame": "FL-01", "dist": "US-01"},
    "B": {"temp": "TP-02", "flame": "FL-02", "dist": "US-02"},
}

DEVICE_NODE = {
    dev: (nid, kind) for nid, ids in DEVICES.items() for kind, dev in ids.items() if dev
}
ID_LINE = re.compile(r"^([A-Z]{2}-\d{2}),([A-Z_]+)(?:,(.*))?$")
SENSOR_FAULT_NAME = {
    "temp": "TEMP_SENSOR_FAULT",
    "flame": "FLAME_SENSOR_FAULT",
    "dist": "DISTANCE_SENSOR_FAULT",
}

FIRE_ON_TEMP = 35.0
FIRE_OFF_TEMP = 33.0
TEMP_VALID = (
    2.0,
    125.0,
)
OBSTACLE_ON_CM = (
    6.0
)
OBSTACLE_OFF_CM = 7.5

LOG_DIR = "logs"
LOG_FILE = os.path.join(LOG_DIR, "dual_arduino_events.csv")
os.makedirs(LOG_DIR, exist_ok=True)

lock = threading.Lock()

nodes = {
    "A": {
        "port": None,
        "last_seen": None,
        "temp": None,
        "flame": None,
        "distance": None,
        "status": "WAITING",
        "fault": None,
        "sensor_fault": None,
        "disconnects": 0,
        "connected": False,
        "stable_since": None,
        "recovery_pending": False,
        "seen": {},
        "kind_fault": {},
    },
    "B": {
        "port": None,
        "last_seen": None,
        "temp": None,
        "flame": None,
        "distance": None,
        "status": "WAITING",
        "fault": None,
        "sensor_fault": None,
        "disconnects": 0,
        "connected": False,
        "stable_since": None,
        "recovery_pending": False,
        "seen": {},
        "kind_fault": {},
    },
}


def log_event(node_id, event, detail=""):
    now = datetime.now().astimezone().isoformat(timespec="seconds")
    new_file = not os.path.exists(LOG_FILE)

    with open(LOG_FILE, "a", newline="", encoding="utf-8") as f:
        writer = csv.writer(f)
        if new_file:
            writer.writerow(["time", "node", "event", "detail"])
        writer.writerow([now, node_id, event, detail])

    print(f"[이벤트] {now} 노드 {node_id}: {event} {detail}", flush=True)


def mark_disconnected(node_id, reason):
    if node_id not in nodes:
        return

    with lock:
        node = nodes[node_id]
        if node["connected"]:
            node["connected"] = False
            node["disconnects"] += 1
            node["stable_since"] = None
            node["recovery_pending"] = False
            node["fault"] = "COMMUNICATION_LOST"

            log_event(
                node_id, "DISCONNECTED", f"count={node['disconnects']}; reason={reason}"
            )


def apply_faults(node_id, node, faults, now):
    new_sensor_fault = ";".join(faults) if faults else None
    old_sensor_fault = node["sensor_fault"]

    if new_sensor_fault != old_sensor_fault:
        if new_sensor_fault:
            log_event(node_id, "SENSOR_FAULT", new_sensor_fault)
        elif old_sensor_fault:
            log_event(node_id, "SENSOR_RECOVERED", old_sensor_fault)

    node["sensor_fault"] = new_sensor_fault

    was_connected = node["connected"]
    node["connected"] = True

    if not was_connected:
        node["stable_since"] = now
        node["recovery_pending"] = True
        log_event(
            node_id, "RECONNECTED", f"waiting for {RECOVERY_SECONDS}s stable data"
        )

    if new_sensor_fault:
        node["fault"] = new_sensor_fault
        node["stable_since"] = None
        node["recovery_pending"] = False
        return

    if node["recovery_pending"]:
        if node["stable_since"] is None:
            node["stable_since"] = now

        stable_time = now - node["stable_since"]

        if stable_time >= RECOVERY_SECONDS:
            node["recovery_pending"] = False
            node["fault"] = None
            log_event(node_id, "RECOVERY_CONFIRMED", f"stable={stable_time:.1f}s")
        else:
            node["fault"] = "RECOVERY_PENDING"
    else:
        node["fault"] = None


def read_id_line(port, m):
    dev, state, value = m.group(1), m.group(2), (m.group(3) or "").strip()
    node_id, kind = DEVICE_NODE[dev]
    now = time.time()
    with lock:
        node = nodes[node_id]
        node["port"] = port
        node["last_seen"] = now
        node["seen"][kind] = now
        kf = node["kind_fault"]
        kf[kind] = None
        try:
            if state == "ERROR":
                raise ValueError(value)
            if kind == "temp":
                node["temp"] = float(value.rstrip("Cc"))
                if not TEMP_VALID[0] <= node["temp"] <= TEMP_VALID[1]:
                    kf[kind] = "TEMP_OUT_OF_RANGE"
            elif kind == "flame":
                if value not in ("DETECTED", "CLEAR"):
                    raise ValueError(value)
                node["flame"] = value
            else:
                node["distance"] = float(value.lower().rstrip("cm"))
                if not 2 <= node["distance"] <= 400:
                    kf[kind] = "DISTANCE_OUT_OF_RANGE"
        except ValueError:
            kf[kind] = SENSOR_FAULT_NAME[kind]
        apply_faults(node_id, node, [f for f in kf.values() if f], now)
    return node_id


def read_node(port):
    node_id = None

    while True:
        try:
            print(f"[연결 중] {port}", flush=True)

            with serial.Serial(port, BAUD_RATE, timeout=1) as ser:
                time.sleep(2)
                print(f"[연결됨] {port}", flush=True)

                while True:
                    raw = ser.readline()
                    if not raw:
                        continue

                    line = raw.decode("utf-8", errors="ignore").strip()

                    id_match = ID_LINE.match(line)
                    if id_match and id_match.group(1) in DEVICE_NODE:
                        node_id = read_id_line(port, id_match)
                        continue

                    match = re.search(r"NODE=([AB]),", line)
                    if not match:
                        continue

                    node_id = match.group(1)

                    if "READY" in line:
                        continue

                    temp_match = re.search(r"TEMP=(-?\d+(?:\.\d+)?)", line)
                    status_match = re.search(r"STATUS=([A-Z_]+)", line)
                    flame_match = re.search(r"FLAME=(DETECTED|CLEAR)", line)
                    dist_match = re.search(r"DIST=(-?\d+(?:\.\d+)?|ERROR)", line)

                    now = time.time()

                    with lock:
                        node = nodes[node_id]
                        node["port"] = port
                        node["last_seen"] = now
                        for kind, dev in DEVICES[node_id].items():
                            if dev:
                                node["seen"][kind] = now

                        faults = []

                        if not temp_match:
                            faults.append("TEMP_DATA_MISSING")
                        else:
                            temp = float(temp_match.group(1))
                            node["temp"] = temp
                            if not TEMP_VALID[0] <= temp <= TEMP_VALID[1]:
                                faults.append("TEMP_OUT_OF_RANGE")

                        if status_match:
                            node["status"] = status_match.group(1)
                        else:
                            node["status"] = "UNKNOWN"

                        if DEVICES[node_id]["flame"]:
                            if flame_match:
                                node["flame"] = flame_match.group(1)
                            else:
                                node["flame"] = "UNKNOWN"
                                faults.append("FLAME_DATA_MISSING")

                        if DEVICES[node_id]["dist"]:
                            if dist_match:
                                value = dist_match.group(1)

                                if value == "ERROR":
                                    node["distance"] = None
                                    faults.append("DISTANCE_SENSOR_FAULT")
                                else:
                                    distance = float(value)
                                    node["distance"] = distance

                                    if not 2 <= distance <= 400:
                                        faults.append("DISTANCE_OUT_OF_RANGE")
                            else:
                                node["distance"] = None
                                faults.append("DISTANCE_DATA_MISSING")

                        apply_faults(node_id, node, faults, now)

        except (serial.SerialException, OSError) as exc:
            mark_disconnected(node_id, str(exc))
            print(f"[연결 끊김] {port}: {exc}", flush=True)
            time.sleep(2)


latched = {}


def node_link(node, now):
    if node["last_seen"] is None:
        return "WAITING"
    if not node["connected"] or now - node["last_seen"] > TIMEOUT_SECONDS:
        return "LOST"
    if node["recovery_pending"]:
        return "RECOVERING"
    return "OK"


def sensor_failed(node, prefix):
    return any(
        f.startswith(prefix) for f in (node["sensor_fault"] or "").split(";") if f
    )


def judge(device_id, on, off, value, state):
    if on(value):
        latched[device_id] = state
    elif off(value):
        latched[device_id] = "NORMAL"
    return latched.get(device_id, "NORMAL")


def device_lines(node_id, node, now):
    link = node_link(node, now)
    if link == "WAITING":
        return []
    ids = DEVICES[node_id]
    lines = []

    def stale(kind):
        seen = node["seen"].get(kind)
        return seen is None or now - seen > TIMEOUT_SECONDS

    if ids["temp"]:
        t = node["temp"]
        if link != "OK" or t is None or stale("temp") or sensor_failed(node, "TEMP_"):
            lines.append((ids["temp"], "ERROR", ""))
        else:
            st = judge(
                ids["temp"],
                lambda v: v >= FIRE_ON_TEMP,
                lambda v: v < FIRE_OFF_TEMP,
                t,
                "FIRE",
            )
            lines.append((ids["temp"], st, f"{t:.1f}C"))

    if ids["flame"]:
        f = node["flame"]
        if (
            link != "OK"
            or f not in ("DETECTED", "CLEAR")
            or stale("flame")
            or sensor_failed(node, "FLAME_")
        ):
            lines.append((ids["flame"], "ERROR", ""))
        else:
            lines.append((ids["flame"], "FIRE" if f == "DETECTED" else "NORMAL", f))

    if ids["dist"]:
        d = node["distance"]
        if (
            link != "OK"
            or d is None
            or stale("dist")
            or sensor_failed(node, "DISTANCE_")
        ):
            lines.append((ids["dist"], "ERROR", ""))
        else:
            st = judge(
                ids["dist"],
                lambda v: v <= OBSTACLE_ON_CM,
                lambda v: v > OBSTACLE_OFF_CM,
                d,
                "OBSTACLE",
            )
            lines.append((ids["dist"], st, f"{d:.1f}cm"))

    return lines


def connect_pi3():
    try:
        sock = socket.create_connection((PI3_HOST, PI3_PORT), timeout=3)
        print(f"[Pi3] 연결됨 {PI3_HOST}:{PI3_PORT}", flush=True)
        return sock
    except OSError as exc:
        print(
            f"[Pi3] 연결 실패 {PI3_HOST}:{PI3_PORT} ({exc}), 다음 주기에 다시",
            flush=True,
        )
        return None


def show_status():
    sock = None
    while True:
        time.sleep(SEND_INTERVAL)
        now = time.time()

        with lock:
            snapshot = {key: value.copy() for key, value in nodes.items()}

        print("\n========== PI1 센서 상태 ==========", flush=True)
        out = []
        for node_id, node in snapshot.items():
            age = (
                "데이터 없음"
                if node["last_seen"] is None
                else f"{now - node['last_seen']:.1f}초 전"
            )
            print(
                f"노드 {node_id} | 포트={node['port']} | "
                f"연결={node_link(node, now)} | 마지막 데이터={age}",
                flush=True,
            )
            if node["fault"]:
                print(f"  오류 정보: {node['fault']}", flush=True)
            for device_id, state, value in device_lines(node_id, node, now):
                line = (
                    f"{device_id},{state},{value}" if value else f"{device_id},{state}"
                )
                print(f"  -> {line}", flush=True)
                out.append(line)

        if PRINT_ONLY or not out:
            print("===================================", flush=True)
            continue

        if sock is None:
            sock = connect_pi3()
        if sock is not None:
            try:
                sock.sendall(("\n".join(out) + "\n").encode())
            except OSError as exc:
                print(f"[Pi3] 보내기 실패 ({exc}), 다시 연결", flush=True)
                sock.close()
                sock = None
        print("===================================", flush=True)


for port in PORTS:
    threading.Thread(target=read_node, args=(port,), daemon=True).start()

try:
    show_status()
except KeyboardInterrupt:
    print("\n모니터링을 종료했습니다.", flush=True)
