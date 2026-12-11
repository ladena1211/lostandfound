# lostandfound
강남대 게임 개발 팀 ( 곽승원 김도형 김수빈 전진재 )

## Unreal Engine 5.7 프로젝트

[AirportUnreal/AbandonedAirport.uproject](AirportUnreal/AbandonedAirport.uproject)를 Unreal Engine 5.7에서 엽니다. Windows에서 프로젝트 모듈을 처음 빌드할 때는 Visual Studio 2022의 C++ 게임 개발 도구가 필요합니다. 기본 레벨은 `/Game/Maps/Airport_Current`입니다.

콘텐츠에는 통합 폐공항 맵, 1인칭 플레이, 문과 충돌, 야간 조명, 식생과 외부 계류장 배경이 포함되어 있습니다.

### 식생 에셋 출처

- [Realistic grass clump](https://www.blenderkit.com/asset-gallery-detail/6fb05a3f-f141-4b94-8e39-18d19337cc49/) · 3dhub
- [Wild Grass Patch 3](https://www.blenderkit.com/asset-gallery-detail/be15a574-a12c-4e1b-abf9-c57be20a8898/) · EB Adventure Photoscans
- [Grass Dead Dry Thin](https://www.blenderkit.com/asset-gallery-detail/7b105db2-5398-4bae-be0d-4c916b3adf1d/) · Amanpreet Bajwa
- [Fern Plant – Sparse Leaves](https://www.blenderkit.com/asset-gallery-detail/bb3bf4df-5848-402e-9266-5f25fc89bdb9/) · Ibrohim Toxirov
- [Dense Wall Ivy Climber](https://www.blenderkit.com/asset-gallery-detail/538125fe-f497-4789-a533-9de21248c2cd/) · naman sharma

2026년 12월 12일 오전 3시 경 (곽승원)

변경 사항 : 
- Q -> 검사
- E -> 정화
- 1번키 -> 왼손에 검사 도구 들기 및 빼기
- 2번키 -> 왼손에 정화 도구 들기 및 빼기

- 저주받은 분실물은 6개이고, 정상적인 분실물은 존재하지 않으며, 저주받은 분실물은 딱히 손으로 들어서 죽는 묘사는 없는 것으로 변경 (차후에 변경 가능해요)
- 저주받은 분실물 목록 : 가죽 서류 가방 , 부엉이 조각상 , 책 , 화분 , 캐리어 , 곰 인형
- 분실물을 각각 3개 , 6개 정화하면 귀신이 30초간 플레이어를 추적
- 귀신은 걷는 플레이어의 이동 속도의 절반
