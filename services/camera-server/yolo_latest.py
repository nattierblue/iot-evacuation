import os
import socket
import time
import urllib.request

import cv2
import numpy as np
import onnxruntime as ort

MODEL_PATH = os.path.expanduser("~/iot_evacuation/models/yolov8n.onnx")
CAMERAS = {
    "A (S1)": ("CM-01", "http://127.0.0.1:8000/camera_A_latest.jpg"),
    "B (S2)": ("CM-02", "http://127.0.0.1:8000/camera_B_latest.jpg"),
}
PI3_HOST = "172.20.10.13"
PI3_PORT = 5000
INPUT_SIZE = 640
CONFIDENCE_THRESHOLD = 0.45
NMS_THRESHOLD = 0.45
SAVE_DIR = "captures/yolo"
SAVE_INTERVAL = 10.0

options = ort.SessionOptions()
options.intra_op_num_threads = 4
options.inter_op_num_threads = 1
session = ort.InferenceSession(MODEL_PATH, sess_options=options, providers=["CPUExecutionProvider"])
input_name = session.get_inputs()[0].name
output_name = session.get_outputs()[0].name
os.makedirs(SAVE_DIR, exist_ok=True)


def fetch(url):
    try:
        data = urllib.request.urlopen(url, timeout=2).read()
    except OSError:
        return None
    return cv2.imdecode(np.frombuffer(data, np.uint8), cv2.IMREAD_COLOR)


def send_pi3(lines):
    try:
        with socket.create_connection((PI3_HOST, PI3_PORT), timeout=1) as sock:
            sock.sendall("".join(lines).encode())
    except OSError:
        pass


def preprocess(frame):
    height, width = frame.shape[:2]
    scale = min(INPUT_SIZE / width, INPUT_SIZE / height)
    new_width, new_height = int(round(width * scale)), int(round(height * scale))
    pad_x, pad_y = (INPUT_SIZE - new_width) // 2, (INPUT_SIZE - new_height) // 2
    canvas = np.full((INPUT_SIZE, INPUT_SIZE, 3), 114, dtype=np.uint8)
    canvas[pad_y:pad_y + new_height, pad_x:pad_x + new_width] = cv2.resize(frame, (new_width, new_height))
    tensor = cv2.cvtColor(canvas, cv2.COLOR_BGR2RGB).transpose(2, 0, 1)[None].astype(np.float32) / 255.0
    return tensor, scale, pad_x, pad_y


def detect(frame):
    tensor, scale, pad_x, pad_y = preprocess(frame)
    predictions = session.run([output_name], {input_name: tensor})[0][0].T
    scores_all = predictions[:, 4]
    boxes, scores = [], []
    for i in np.flatnonzero(scores_all >= CONFIDENCE_THRESHOLD):
        cx, cy, w, h = predictions[i, :4]
        x1 = int(max(0, (cx - w / 2 - pad_x) / scale))
        y1 = int(max(0, (cy - h / 2 - pad_y) / scale))
        x2 = int(min(frame.shape[1] - 1, (cx + w / 2 - pad_x) / scale))
        y2 = int(min(frame.shape[0] - 1, (cy + h / 2 - pad_y) / scale))
        if x2 > x1 and y2 > y1:
            boxes.append([x1, y1, x2 - x1, y2 - y1])
            scores.append(float(scores_all[i]))
    if not boxes:
        return []
    keep = cv2.dnn.NMSBoxes(boxes, scores, CONFIDENCE_THRESHOLD, NMS_THRESHOLD)
    return [(boxes[k][0], boxes[k][1], boxes[k][0] + boxes[k][2], boxes[k][1] + boxes[k][3], scores[k])
            for k in np.asarray(keep).flatten()]


print("사람 판별 시작 (카메라 서버의 최신 사진 사용). 끄려면 Ctrl+C")
last_save = 0.0
try:
    while True:
        parts, lines = [], []
        for name, (device_id, url) in CAMERAS.items():
            frame = fetch(url)
            if frame is None:
                parts.append(f"{name}: 사진 없음")
                continue
            start = time.monotonic()
            people = detect(frame)
            took = time.monotonic() - start
            parts.append(f"{name}: 사람 {len(people)}명 ({took:.2f}초)")
            lines.append(f"{device_id},{'PERSON' if people else 'CLEAR'},{len(people)}\n")
            if people and time.monotonic() - last_save >= SAVE_INTERVAL:
                for x1, y1, x2, y2, score in people:
                    cv2.rectangle(frame, (x1, y1), (x2, y2), (0, 255, 0), 2)
                    cv2.putText(frame, f"Person {score:.2f}", (x1, max(20, y1 - 8)), cv2.FONT_HERSHEY_SIMPLEX, 0.5, (0, 255, 0), 2)
                cv2.imwrite(os.path.join(SAVE_DIR, f"person_{name[0]}_{time.strftime('%Y%m%d_%H%M%S')}.jpg"), frame)
                last_save = time.monotonic()
        send_pi3(lines)
        print(" | ".join(parts), flush=True)
except KeyboardInterrupt:
    print("\n판별 종료")
