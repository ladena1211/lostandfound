# Player Hazmat 최종 인계

UE 5.7.4 기준. /Game/PlayerHazmat은 에셋 전용 경로다. 검증 프로젝트는 UE_Player_Validation/PlayerValidation.uproject다.

## FBX 임포트

- 전신 SK_Player_FullBody로 SKEL_Player_Hazmat을 생성하고 팔 SK_Player_FP_Arms와 애니메이션 27개에 같은 Skeleton을 지정한다.
- 메시 Import Rotation은 Roll 0°, Pitch 0°, Yaw 0°, Uniform Scale 1. Convert Scene, Convert Scene Unit, Force Front X Axis와 Import Normals and Tangents를 사용한다.
- 애니메이션 Import Rotation은 Roll 0°, Pitch 0°, Yaw -90.0°, Uniform Scale 1. 동일 Skeleton, 24 FPS Custom Sample Rate, Import Mesh 해제를 사용한다.
- Use T0 As Ref Pose 및 Update Skeleton Reference Pose는 해제한다. 전신은 높이 180 cm이며 +X 전방, Z-Up이다. 팔 정규 UV는 UV0이며 원본 백업은 UV1이다. Epic Manny 직접 호환은 별도 검증 대상이다.

## 텍스처와 채널

- M_Player_FullBody와 M_Player_FP_Arms는 UV0, 탄젠트 공간 Normal을 사용한다. Base Color만 sRGB다. Roughness와 Metallic은 Masks, Normal은 Normalmap 압축으로 가져온다.
- 패키지 Normal 파일은 원본 방향으로 두고 Unreal Normal 텍스처의 Flip Green Channel을 한 번 적용한다. 실제 조명 비교는 미검증이다.
- FBX SDK가 두 메시의 바인드 포즈를 재구성했다. 재구성 후 UE에서 본 계층 80개와 전신·팔의 레퍼런스 포즈 일치를 대조했다.

## Action과 Notify

| Action | 초 | 재생 |
|---|---:|---|
| AN_Player_Idle | 4.000 | 반복 |
| AN_Player_Walk | 2.333 | 반복 |
| AN_Player_Run | 1.250 | 반복 |
| AN_Player_Crouch_Idle | 4.958 | 반복 |
| AN_Player_Crouch_Walk | 3.958 | 반복 |
| AN_Player_Jump | 1.958 | 단발 |
| AN_Player_Fall | 3.000 | 단발 |
| AN_Player_Death | 5.542 | 단발 |
| AN_Player_Hit_Head | 1.833 | 단발 |
| AN_Player_Hit_Stomach | 1.542 | 단발 |
| AN_Player_Fold_Arms | 17.083 | 단발 |
| AN_Player_FP_Idle | 4.000 | 반복 |
| AN_Player_FP_Walk | 2.333 | 반복 |
| AN_Player_FP_Run | 1.250 | 반복 |
| AN_Player_FP_Crouch | 3.000 | 반복 |
| AN_Player_FP_Pickup | 0.792 | 단발 |
| AN_Player_FP_Hold | 3.000 | 반복 |
| AN_Player_FP_Hold_TwoHands | 3.000 | 반복 |
| AN_Player_FP_Drop | 0.583 | 단발 |
| AN_Player_FP_Inspect | 3.000 | 단발 |
| AN_Player_FP_Interact | 0.792 | 단발 |
| AN_Player_FP_Flashlight_Hold | 3.000 | 반복 |
| AN_Player_FP_Flashlight_Equip | 0.792 | 단발 |
| AN_Player_FP_Flashlight_Unequip | 0.792 | 단발 |
| AN_Player_FP_Flashlight_Walk | 2.333 | 반복 |
| AN_Player_FP_Flashlight_Run | 1.250 | 반복 |
| AN_Player_FP_Hit | 0.583 | 단발 |

| Notify | Action | 프레임 | 초 |
|---|---|---:|---:|
| AttachItem | AN_Player_FP_Pickup | 10 | 0.375 |
| ReleaseItem | AN_Player_FP_Drop | 7 | 0.250 |
| InteractContact | AN_Player_FP_Interact | 11 | 0.417 |
| EquipFlashlight | AN_Player_FP_Flashlight_Equip | 5 | 0.167 |
| UnequipFlashlight | AN_Player_FP_Flashlight_Unequip | 17 | 0.667 |

## 플레이 구성과 인계

- Capsule Half Height 90 cm, 카메라 Capsule 상대 Z 78 cm로 바닥 기준 168 cm를 맞췄다. World FOV 90°, First Person FOV 90°, First Person Scale 0.60에서 시작한다.
- 전신에 Owner No See와 Cast Hidden Shadow, 팔에 Only Owner See와 First Person Primitive Type을 적용한다. 발 접지 검증용 권장 속도는 걷기 115.5, 달리기 420.8, 웅크리기 87.9 cm/s다.
- Socket_Item_R과 Socket_Flashlight_R은 hand_r, Socket_Item_L은 hand_l이다. Unreal 본 로컬 Transform과 Notify 시간은 UE_Handoff.json에 기록했다.
- 에디터에서 검증 프로젝트의 L_PlayerQA를 열고 Play한다. WASD, 마우스, Shift, Ctrl, E(줍기), Q(놓기), I(살펴보기), R(상호작용), F(손전등), H(피격), V(팔 시야 설정)를 사용한다.
- 검증 플레이어는 테스트에 사용한다. 실제 아이템 메시로 손가락 IK와 접촉을 다시 맞춘다.
- Blender의 기존 표본에서 Pickup 접근 중 4.05 mm, Drop 분리 후 2.62 mm 관통을 기록했다. 실제 게임 아이템의 충돌 및 잡기 전환은 추가 검증 대상이다.
- FBX 납품과 UE Migrate 패키지는 별도다. UE 패키지 Content/PlayerHazmat 경로를 유지한다.

## 실제 PIE 기록

- 첫 시도는 셰이더 준비 중 로그가 끝났고 캐시를 사용한 D3D11 시도에서 장치 연결이 끊겼다. 이전 NullRHI 시도는 뷰포트 프레임 처리에서 정수 0 나누기 예외로 종료됐다.
- 재개 시 NullRHI에서 실제 PIE에 진입해 Idle, Walk 및 WASD 이동을 기록했다. Shift+W 표본에서는 Run 전환이 발생하지 않았다. 로그가 D 이동 직후 끝나 종료 원인을 확인할 수 없었다.
- 웅크리기, 마우스 시점, 벽 클리핑, 그림자, 피격 및 아이템 상호작용은 PIE 미검증이다. Preview의 이미지와 동영상은 Blender에서 제작했다.

## 이전 작업본 체크섬

- 재개 직후부터 기존 매니페스트와 SHA-256이 다른 파일이 확인됐다. Player_Phase1.blend. 비교값은 UE_Handoff.json에 기록했다.
