# 실시간 위험 감지 및 동적 대피 경로 안내 시스템

IoT 프로젝트 4조: 20225005 장관유, 20210082 장예서

센서로 화재나 장애물을 감지하면 경로를 다시 계산해 유도등(LED)과 LCD가 안전한 출구 쪽을 가리키도록 바꾸는 대피 안내 시스템이다. 기존 유도등은 상황과 상관없이 같은 방향만 가리키지만 이 시스템에서는 위험이 생길 때마다 Dijkstra로 경로를 다시 구한다.

## 폴더 구조

```
firmware/
  sensor-node/            아두이노 스케치 (Arduino_A, Arduino_B)
services/
  sensor-gateway/         감지 노드
  camera-server/          영상 노드
  guidance-controller/    경로·안내 노드
  web-console/            웹 관제 노드
config/
  site/                   실제 건물 설정
  demo/                   설정 교체 시연용 다른 건물 설정
  examples/               예시 설정
deploy/
  hosts                   프로그램 ↔ Pi 대응표 (IP, ssh 별칭)
  sync.sh                 맥의 코드와 설정을 각 Pi로 보내고 evacd 빌드
  start.sh                네 프로그램을 한 번에 켜기
docs/                     발표 자료
```

## 준비

**네트워크**: Pi 네 대와 맥이 같은 네트워크에 있어야 한다. IP는 `deploy/hosts`에 적고, 맥의 `~/.ssh/config`에 `pi1`~`pi4` 별칭을 만들어 둔다.

**Pi마다 필요한 것**

| 장치 | 필요한 것                                                    |
| ---- | ------------------------------------------------------------ |
| Pi 1 | `pyserial` (`services/sensor-gateway/requirements.txt`), 아두이노 2대 USB 연결 |
| Pi 2 | `opencv`, 웹캠 2대. 사람 판별을 쓰려면 `onnxruntime` (`requirements-yolo.txt`)과 모델 `~/iot_evacuation/models/yolov8n.onnx` |
| Pi 3 | `gcc`, `wiringPi`, `libsqlite3-dev`, I2C 켜기 (LCD 3대)      |

**관리자 비밀번호**: 관제 화면 로그인용 비밀번호 파일을 맥에서 만든다. (저장소에 올라가지 않음)

```
echo '비밀번호' > services/web-console/password.txt
```

## 실행(맥 기준)

```
bash deploy/sync.sh      # 코드와 설정을 Pi로 보내고 evacd 빌드 (코드나 설정을 바꿨을 때만)
bash deploy/start.sh     # 프로그램을 순서대로 켜고 상태 확인
```

마지막에 `G1 ↓ · G2 ↓ · G3 ←`가 보이면 준비가 끝난 것이다.

- 관제 화면: `http://<Pi 4 주소>:8080`, 아이디 `admin`
- 사람 판별 (`start.sh`로 켜지지 않음):
  ```
  ssh pi2
  ~/iot_evacuation/.venv-yolo/bin/python ~/iot-evacuation/services/camera-server/yolo_latest.py
  ```
- 끄기: `ssh pi3 'pkill -x evacd'`. 정상 종료하면 유도등은 기본 방향을, LCD는 `SYSTEM OFF`를 표시한다.

## 설정 바꾸기

`config/site/`에 설정 파일 4개가 있다.

| 파일 | 내용 |
| --- | --- |
| `map.conf` | 지도와 한 칸의 실제 길이 |
| `points.conf` | 출구·관찰 지점·안내 지점의 위치와 기본 방향 |
| `devices.conf` | 센서·LED·LCD·카메라가 어느 지점에 어떻게 연결됐는지 |
| `policy.conf` | 화재 처리 값, 끊김·복구 기준, 조작을 허용할 관제 노드 주소 |

파일을 고친 뒤 `sync.sh`와 `start.sh`를 다시 돌린다. 설정이 틀리면 `evacd`가 `[설정 오류] 파일:줄번호`를 남기고 켜지지 않는다. 다른 건물로 바꿔 보려면 `config/demo/`의 파일을 `config/site/`에 덮어쓰면 된다.

## 현장 점검

전체가 켜진 상태에서 Pi 3에서 실행한다.

```
cd ~/iot-evacuation/services/guidance-controller
sudo ./evacctl test             # 장치 대조 → LED·LCD → 센서
sudo ./evacctl test outputs     # LED·LCD만
sudo ./evacctl test LD-03       # 장치 하나만
./evacctl test report           # 점검 기록 보기
```

## 기록 보기

| 프로그램 | 기록 |
| --- | --- |
| 감지 노드 | `ssh pi1 'tail -20 /tmp/mon.log'` |
| 영상 노드 | `ssh pi2 'tail -20 /tmp/cam.log'` |
| 경로·안내 노드 | `ssh pi3 'tail -20 /tmp/evacd.log'` |
| 관제 노드 | `ssh pi4 'tail -20 /tmp/web.log'` |

이력과 점검 기록은 Pi 3의 `services/guidance-controller/evac.db`에 남는다.
