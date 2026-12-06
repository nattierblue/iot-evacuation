#!/bin/bash

HOSTS="$(dirname "$0")/hosts"
ssh_of() { awk -v p="$1" '$1 == p {print $4}' "$HOSTS"; }
ip_of()  { awk -v p="$1" '$1 == p {print $3}' "$HOSTS"; }
GW=$(ssh_of sensor-gateway)
CTRL=$(ssh_of guidance-controller)
WEB=$(ssh_of web-console)
CAM=$(ssh_of camera-server)
CTRL_IP=$(ip_of guidance-controller)
WEB_IP=$(ip_of web-console)
R='~/iot-evacuation/services'

echo "[0/5] 이미 돌고 있는 것 끄는 중"
ssh "$GW" 'pkill -f dual_arduino_monitor' 2>/dev/null
ssh "$WEB" 'pkill -f "server.py --node"' 2>/dev/null
ssh "$CTRL" 'pkill -x evacd' 2>/dev/null
ssh "$CAM" 'pkill -f dual_camera_monitor' 2>/dev/null
sleep 2

echo "[1/5] 안내 제어기 guidance-controller ($CTRL) 켜는 중"
ssh "$CTRL" "(cd $R/guidance-controller && exec nohup ./evacd) > /tmp/evacd.log 2>&1 < /dev/null &"
sleep 3

echo "[2/5] 센서 게이트웨이 sensor-gateway ($GW) 켜는 중"
ssh "$GW" "(cd $R/sensor-gateway && exec nohup ~/iot_evacuation/.venv/bin/python -u dual_arduino_monitor.py) > /tmp/mon.log 2>&1 < /dev/null &"

echo "[3/5] 카메라 서버 camera-server ($CAM) 켜는 중"
ssh "$CAM" "(cd $R/camera-server && exec nohup python3 -u dual_camera_monitor.py) > /tmp/cam.log 2>&1 < /dev/null &"

echo "[4/5] 웹 관제 web-console ($WEB) 켜는 중"
ssh "$WEB" "(cd $R/web-console && exec nohup python3 server.py --node $CTRL_IP) > /tmp/web.log 2>&1 < /dev/null &"
echo "     센서 확인까지 20초 기다리는 중"
sleep 20

echo "[5/5] 안내 제어기 화면 마지막 줄 (관제 화면에서 G1 ↓ · G2 ↓ · G3 ← 이면 준비 끝)"
ssh "$CTRL" "tail -5 /tmp/evacd.log"

echo
echo "관제 화면: http://$WEB_IP:8080"
echo "센서 게이트웨이 기록 보기: ssh $GW 'tail -20 /tmp/mon.log'"
echo "카메라 서버 기록 보기: ssh $CAM 'tail -20 /tmp/cam.log'"
