# 공통 데이터

`MeshData.h`는 정점 위치·법선과 삼각형 인덱스를 담는다. `MeshIo.h`는 [SOR_MESH v1](../../docs/data/mesh-format.md) 파일을 `MeshData`로 읽고 쓰며, 실패하면 경로·줄·구역을 담은 `MeshIoError`를 돌려주고 기존 메시를 유지한다. `SceneTypes.h`는 좌표·크기, 미로 벽 비트, 모델·역할, 배치와 플레이어의 공통 타입을 담는다. 공통 값과 계약은 [데이터 규격](../../docs/data/README.md)과 함께 변경한다.
