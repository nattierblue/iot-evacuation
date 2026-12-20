#!/bin/bash
set -e
cd "$(dirname "$0")/.."
ssh_of() { awk -v p="$1" '$1 == p {print $4}' deploy/hosts; }
GW=$(ssh_of sensor-gateway)
CTRL=$(ssh_of guidance-controller)
WEB=$(ssh_of web-console)
CAM=$(ssh_of camera-server)

echo "[1/4] guidance-controller → $CTRL"
ssh "$CTRL" 'mkdir -p ~/iot-evacuation/services ~/iot-evacuation/config'
rsync -a --exclude evacd --exclude evacctl --exclude 'evac.db*' services/guidance-controller "$CTRL":iot-evacuation/services/
rsync -a config/site config/demo "$CTRL":iot-evacuation/config/
ssh "$CTRL" 'cd ~/iot-evacuation/services/guidance-controller &&
  if [ ! -f evac.db ] && [ -f ~/iot-evacuation/pi3/evac.db ]; then
    cp ~/iot-evacuation/pi3/evac.db . && echo "  예전 위치(pi3/)의 evac.db 를 복사함"
  fi &&
  make -s && echo "  빌드 끝"'

echo "[2/4] sensor-gateway → $GW"
ssh "$GW" 'mkdir -p ~/iot-evacuation/services'
rsync -a --exclude __pycache__ --exclude logs services/sensor-gateway "$GW":iot-evacuation/services/

echo "[3/4] web-console → $WEB"
ssh "$WEB" 'mkdir -p ~/iot-evacuation/services'
rsync -a services/web-console "$WEB":iot-evacuation/services/

echo "[4/4] camera-server → $CAM"
ssh "$CAM" 'mkdir -p ~/iot-evacuation/services'
rsync -a --exclude __pycache__ --exclude captures services/camera-server "$CAM":iot-evacuation/services/

echo "끝. 켜기: bash deploy/start.sh"
