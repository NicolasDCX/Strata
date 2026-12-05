se_add_test(se_sculpt_tests sculpt
    AppControllerTests.cpp
    BrushTests.cpp
    CompactAdjacencySculptTests.cpp
    DenseRefitTests.cpp
    DerivedNeighborsSculptTests.cpp
    HistoryStagingTests.cpp
    IncrementalConeTests.cpp
    PagedSculptTests.cpp
    ParallelGatherTests.cpp
    ParallelMarkingTests.cpp
    OverlappedPrepareTests.cpp
    ParallelRegionTests.cpp
    SmoothBinningTests.cpp
    SmoothKernelTests.cpp
    MoveCoalescingTests.cpp
    PrepareCommitTests.cpp
    ParallelTests.cpp
    StrokeTests.cpp
    SymmetryParallelTests.cpp
    SymmetryTests.cpp
    UndoTests.cpp)
target_link_libraries(se_sculpt_tests PRIVATE se_application)
