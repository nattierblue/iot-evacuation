import cv2
import os
import time
import csv
import threading
from datetime import datetime
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer

CAMERAS = {
    "A": "/dev/video0",
    "B": "/dev/video2",
}

CAPTURE_DIR = "captures"
LOG_DIR = "logs"
SNAPSHOT_INTERVAL = 1
HTTP_PORT = 8000
RETRY_INTERVAL = 3
FRAME_WIDTH = 640
FRAME_HEIGHT = 480

os.makedirs(CAPTURE_DIR, exist_ok=True)
os.makedirs(LOG_DIR, exist_ok=True)

log_lock = threading.Lock()
stop_event = threading.Event()
states = {
    name: {
        "online": False,
                "last_success": None,
        "failures": 0,
    }
    for name in CAMERAS
}


def now_text():
    return datetime.now().astimezone().isoformat(timespec="seconds")


def log_event(camera, event, detail=""):
    log_path = os.path.join(LOG_DIR, "dual_camera_events.csv")
    with log_lock:
        new_file = not os.path.exists(log_path) or os.path.getsize(log_path) == 0
        with open(log_path, "a", newline="") as file:
            writer = csv.writer(file)
            if new_file:
                writer.writerow(["time", "camera", "event", "detail"])
            writer.writerow([now_text(), camera, event, detail])

    print(f"[{now_text()}] Camera {camera} | {event} | {detail}", flush=True)


def save_atomic(path, frame):
    tmp = path + ".tmp.jpg"
    if not cv2.imwrite(tmp, frame):
        return False
    os.replace(tmp, path)
    return True


def camera_worker(name, device):
    last_snapshot_time = 0
    filename = os.path.join(CAPTURE_DIR, f"camera_{name}_latest.jpg")

    while not stop_event.is_set():
        cap = None

        try:
            cap = cv2.VideoCapture(device, cv2.CAP_V4L2)
            cap.set(cv2.CAP_PROP_FRAME_WIDTH, FRAME_WIDTH)
            cap.set(cv2.CAP_PROP_FRAME_HEIGHT, FRAME_HEIGHT)

            if not cap.isOpened():
                raise RuntimeError(f"Cannot open {device}")

            while not stop_event.is_set():
                ret, frame = cap.read()
                if not ret or frame is None:
                    raise RuntimeError("No frame received")

                if not states[name]["online"]:
                    states[name]["online"] = True
                    log_event(name, "ONLINE", f"device={device}")

                states[name]["failures"] = 0
                states[name]["last_success"] = time.time()

                now = time.time()
                if now - last_snapshot_time >= SNAPSHOT_INTERVAL:
                    save_atomic(filename, frame)
                    last_snapshot_time = now

                time.sleep(0.03)

        except Exception as exc:
            states[name]["failures"] += 1

            if states[name]["online"]:
                states[name]["online"] = False
                log_event(name, "OFFLINE", str(exc))
            else:
                print(
                    f"[{now_text()}] Camera {name} | WAITING | {exc}",
                    flush=True,
                )

            stop_event.wait(RETRY_INTERVAL)

        finally:
            if cap is not None:
                cap.release()

    log_event(name, "STOPPED", "monitor stopped")


class SnapshotHandler(SimpleHTTPRequestHandler):

    def end_headers(self):
        self.send_header("Cache-Control", "no-store")
        self.send_header("Access-Control-Allow-Origin", "*")
        super().end_headers()

    def log_message(self, *args):
        pass


def http_server():
    server = ThreadingHTTPServer(("0.0.0.0", HTTP_PORT), partial(SnapshotHandler, directory=CAPTURE_DIR))
    print(f"사진 주소: http://<이 Pi 주소>:{HTTP_PORT}/camera_A_latest.jpg (B도 같음)", flush=True)
    server.serve_forever()


def status_reporter():
    while not stop_event.wait(5):
        print("\n========== PI2 DUAL CAMERA STATUS ==========", flush=True)

        for name, device in CAMERAS.items():
            state = states[name]
            status = "ONLINE" if state["online"] else "OFFLINE"
            print(
                f"Camera {name} | Device={device} | "
                f"State={status} | Failures={state['failures']}",
                flush=True,
            )

        print("============================================\n", flush=True)


def main():
    print("Starting Pi2 dual camera monitor...", flush=True)
    print("Press Ctrl+C to stop.", flush=True)

    threads = []

    for name, device in CAMERAS.items():
        thread = threading.Thread(
            target=camera_worker,
            args=(name, device),
            daemon=True,
        )
        thread.start()
        threads.append(thread)

    reporter = threading.Thread(target=status_reporter, daemon=True)
    reporter.start()

    threading.Thread(target=http_server, daemon=True).start()

    try:
        while True:
            time.sleep(1)
    except KeyboardInterrupt:
        print("\nStopping monitor...", flush=True)
        stop_event.set()

        for thread in threads:
            thread.join(timeout=5)

        print("Monitor stopped.", flush=True)


if __name__ == "__main__":
    main()
