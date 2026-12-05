se_add_test(se_geometry_tests geometry
    BvhTests.cpp
    ChunkLodTests.cpp
    ChunkedBvhTests.cpp
    CompactAdjacencyTests.cpp
    CoreTests.cpp
    DerivedNeighborsTests.cpp
    EditRegionTests.cpp
    IcosphereCacheTests.cpp
    IcosphereTests.cpp
    IntersectTests.cpp
    MeshTests.cpp
    NormalConeTests.cpp
    OrbitCameraTests.cpp
    PagedMeshTests.cpp
    ResidencyTests.cpp
    SpatialOrderTests.cpp)
target_link_libraries(se_geometry_tests PRIVATE se_geometry)
# OrbitCamera is pure math (glm only); build it in directly rather than linking
# se_renderer and its Qt/Vulkan dependencies.
target_sources(se_geometry_tests PRIVATE "${CMAKE_SOURCE_DIR}/src/Renderer/OrbitCamera.cpp")
