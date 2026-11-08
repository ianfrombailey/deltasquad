add_library(Engine STATIC
    Src/EngineClasses.cpp
    Src/EngineNativeStubs.cpp
    Src/UnAudio.cpp
    Src/UnCamera.cpp
    Src/UnCanvas.cpp
    Src/UnEngine.cpp
    Src/UnFont.cpp
    Src/UnActor.cpp
    Src/UnAudio.cpp
    Src/UnGame.cpp
    Src/UnIMuse.cpp
    Src/UnIn.cpp
    Src/UnLevel.cpp
    Src/UnKarma.cpp
    Src/UnModel.cpp
    Src/UnNetDrv.cpp
    Src/UnOctree.cpp
    Src/UnURL.cpp
    Src/UnRender.cpp
    Src/UnParticleRender.cpp
    Src/UnPendingLevel.cpp
    Src/UnRenderLevel.cpp
    Src/UnRenderResource.cpp
    Src/UnRenderUtil.cpp
    Src/UnSkeletalMesh.cpp
    Src/UnPath.cpp
    Src/UnProfile.cpp
    Src/UnSquad.cpp
    Src/UnStaticMesh.cpp
    Src/UnStimulus.cpp
    Src/UnTerrain.cpp
    Src/UnTex.cpp
)
target_include_directories(Engine PUBLIC Inc)
target_link_libraries(Engine PUBLIC Core Karma)
