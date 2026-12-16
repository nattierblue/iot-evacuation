import cv2
import os
import time
from datetime import datetime

CAMERAS = {
    "A": "/dev/video0",
    "B": "/dev/video2",
}

SAVE_DIR = "captures"
os.makedirs(SAVE_DIR, exist_ok=True)

def test_camera(name, device):
    print(f"\n===== Camera {name}: {device} =====")

    cap = cv2.VideoCapture(device, cv2.CAP_V4L2)

    if not cap.isOpened():
        print(f"[ERROR] Camera {name}: cannot open device")
        cap.release()
        return False

    cap.set(cv2.CAP_PROP_FRAME_WIDTH, 640)
    cap.set(cv2.CAP_PROP_FRAME_HEIGHT, 480)

    frame = None
    for attempt in range(10):
        ret, current_frame = cap.read()
        if ret and current_frame is not None:
            frame = current_frame
            break
        time.sleep(0.3)

    if frame is None:
        print(f"[ERROR] Camera {name}: no frame received")
        cap.release()
        return False

    timestamp = datetime.now().strftime("%Y%m%d_%H%M%S")
    filename = f"{SAVE_DIR}/camera_{name}_{timestamp}.jpg"

    if cv2.imwrite(filename, frame):
        height, width = frame.shape[:2]
        print(f"[OK] Camera {name}: frame received")
        print(f"Resolution: {width}x{height}")
        print(f"Image saved: {filename}")
        cap.release()
        return True

    print(f"[ERROR] Camera {name}: failed to save image")
    cap.release()
    return False

if __name__ == "__main__":
    results = {}

    for name, device in CAMERAS.items():
        results[name] = test_camera(name, device)

    print("\n========== TEST SUMMARY ==========")
    for name, success in results.items():
        status = "PASS" if success else "FAIL"
        print(f"Camera {name}: {status}")

    print(f"Passed: {sum(results.values())}/{len(results)}")
