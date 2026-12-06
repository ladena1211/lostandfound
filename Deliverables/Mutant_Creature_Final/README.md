# Mutant Creature Final

Blender 5.3.0 · Unreal Engine 5.7.4 · 24fps

## Skeletal Mesh

1. `Mesh/SK_Mutant.fbx`를 가져올 때 **Skeletal Mesh**를 선택한다. 이 에셋에서 새 Skeleton을 만들고, 아래 애니메이션에도 같은 Skeleton을 지정한다.
2. **Import Mesh**를 켜고 **Import Animations**, **Import Materials**, **Import Textures**, **Use T0 As Ref Pose**, **Update Skeleton Reference Pose**를 끈다. **Import Normals and Tangents**를 선택한다.
3. **Convert Scene**, **Convert Scene Unit**, **Force Front XAxis**를 켜고 Uniform Scale을 1, Import Rotation을 0°로 둔다. 확인된 Rest 결과는 높이 200cm, Z-up, +X 전방이다. [Epic FBX Import Options](https://dev.epicgames.com/documentation/en-us/unreal-engine/fbx-import-options-reference-in-unreal-engine?application_version=5.7)
4. 메시와 Armature의 원점은 바닥 중앙에 가깝다. UE에서 본 `root`의 기준 위치는 약 X −12.11cm, Y −1.95cm, Z 0cm다. Capsule은 본 좌표 대신 Skeletal Mesh 컴포넌트 원점과 시각적 발 위치를 기준으로 정렬한다. 일반적인 Character 구성에서는 Mesh 상대 Z를 Capsule Half Height만큼 내려 놓고 실제 발 접지를 확인한다.

## Animation Sequences

`Animations/`의 FBX 7개를 개별 Animation Sequence로 가져온다. **Import Mesh**를 끄고 **Import Animations**, **Import Bone Tracks**를 켠다. 위에서 만든 Skeleton을 지정하고 **Animation Length = Exported Time**, **Custom Sample Rate = 24**, **Use Default Sample Rate = Off**를 사용한다. UE 5.7.4 **Legacy FBX Importer**를 사용한다. Interchange FBX가 활성화된 경우 `Interchange.FeatureFlags.Import.FBX 0`으로 Legacy 경로를 선택할 수 있다. 애니메이션 단독 임포트에서는 **Import Rotation의 Z축 Yaw = −90°**, **Uniform Scale = 1**을 사용한다. FBX 위치 값은 이미 cm다. 메시 임포트의 Yaw는 0°다. 이 조합에서 7개 시퀀스의 포즈와 본 스케일을 비교했다. [Epic Interchange 설정](https://dev.epicgames.com/documentation/unreal-engine/importing-assets-using-interchange-in-unreal-engine?application_version=5.7)

| 클립 | 길이 | 반복 |
| --- | ---: | --- |
| Idle | 4.958초 | 켬 |
| Walk | 4.958초 | 켬 |
| Run | 1.250초 | 켬 |
| Detect | 1.958초 | 끔 |
| Attack | 6.583초 | 끔 |
| Search | 4.958초 | 끔 |
| Hit | 1.958초 | 끔 |

- Walk와 Run은 제자리 클립이다. Root Motion 추출은 끄고 Character Movement로 이동한다. 초기 속도는 **Walk 113cm/s**, **Run 548cm/s**로 설정해 볼 수 있다. 24fps에서 지면에 가까운 양발 toe 본의 후방 속도 중앙값을 사용했다(Walk 144개, Run 17개 프레임 간격). 게임에서 방향 전환과 접지에 맞춰 튜닝한다.
- Attack의 준비는 원본 **40–48f**(1.625–1.958초), 활성 구간은 **48–52f**(1.958–2.125초), 회복은 **52–60f**(2.125–2.458초)다. 원본 프레임 1을 0초로 계산했다. 타격 Notify의 초기 시점은 **50f / 2.042초**다.

## PBR Material

| 파일 | Material 연결 | UE 텍스처 설정 |
| --- | --- | --- |
| T_Mutant_BaseColor.jpg / T_Mutant_BaseColor_4K.png | Base Color | sRGB 켬, Default 압축. 8K JPEG 원본과 대체용 4K 무손실 PNG |
| T_Mutant_Normal.jpg | Normal | sRGB 끔, Normalmap 압축 |
| T_Mutant_Metallic.jpg | Metallic | sRGB 끔, Masks 압축, R 채널 |
| T_Mutant_Roughness.jpg | Roughness | sRGB 끔, Masks 압축, R 채널 |

Normal JPEG의 Green/Y 채널은 원본 상태다. UE의 Normalmap 압축을 사용한 뒤 방향성 조명에서 돌출부와 눌린 부분의 음영을 확인한다. Y 방향이 뒤집힌 것이 확인될 때만 해당 텍스처의 **Flip Green Channel**을 적용한다.

## 검수 범위

Blender에서 FBX를 재가져와 메시, UV, 웨이트, 본 계층과 7개 애니메이션의 시작·중간·종료를 비교했다. Unreal 검수는 격리된 UE 5.7.4 프로젝트에서 수행했다. 팀 프로젝트의 머티리얼 조명, Normal Y 방향, Capsule 충돌, 이동 중 발 접지 및 Notify 기반 타격은 통합 시 확인한다.
