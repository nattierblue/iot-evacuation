# 설정

| 폴더 | 내용 |
| --- | --- |
| `site/` | 실제 건물 설정. 1 지도(`map.conf`) → 2 지점과 기본 방향(`points.conf`) → 3 장치(`devices.conf`) → 4 운영 기준(`policy.conf`) |
| `examples/small/` | 다른 건물 예 (ㄷ자 복도, 출구 2개) |

검사는 `services/guidance-controller`에서 한다. 경로·안내 노드(evacd)는 켜질 때 `site/`를 읽고 같은 검사를 하며, 틀리면 시작하지 않는다.

```
./evacctl config validate                    # site 를 단계별로 검사
./evacctl config preview                     # 상황별 안내 미리 보기
sudo systemctl restart evacd                 # 고친 설정을 노드에 반영 (다시 시작)
./evacctl config validate ../../config/examples/small
```
