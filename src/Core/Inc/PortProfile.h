// port: a sampling profiler. the game thread only keeps a stack of zone numbers (two stores per zone); another
// thread looks at it about once a millisecond, so zones cost next to nothing and can sit around small things.
#pragma once
#include <atomic>
#include <cstdio>

enum EPortZone
{
    PZ_None,
    PZ_EngineTick,      // UGameEngine::Tick, all of it
    PZ_LevelTick,       // the level's actors, scripts and physics
    PZ_Karma,           // karma physics step
    PZ_KarmaTrilist,    // ragdolls' nearby triangles
    PZ_KarmaContacts,   // contacts for the step
    PZ_KarmaWorld,      // the world step: collision and dynamics
    PZ_Audio,           // audio update
    PZ_ClientTick,      // the client: input and drawing the views
    PZ_Draw,            // UGameEngine::Draw
    PZ_PlayerNode,      // FPlayerSceneNode::Render
    PZ_Level,           // RenderLevel
    PZ_Gather,          // lights and projectors for the frame
    PZ_BspWalk,         // visibility through the bsp
    PZ_BspDraw,         // world surfaces
    PZ_Terrain,
    PZ_Actors,          // visible actors
    PZ_StaticMeshActor,
    PZ_SkeletalActor,
    PZ_EmitterActor,
    PZ_ActorLighting,   // per actor light lists
    PZ_Translucent,
    PZ_ShadowBitmaps,
    PZ_Helmet,          // helmet hud and frame scene
    PZ_UI,              // interactions, canvas, player names
    PZ_FrameFX,         // frame effects: accumulate, mip and draw the working target
    PZ_Present,         // the end of the frame: swap and gpu wait
    PZ_SetStreams,
    PZ_Skinning,
    PZ_ParticleFill,
    PZ_DynamicCopy,     // other dynamic vertex streams
    PZ_PushPasses,
    PZ_SubmitFixed,
    PZ_FillState,
    PZ_FillWork,
    PZ_SubmitHw,
    PZ_HwInputs,
    PZ_DrawHw,
    PZ_Canvas,          // 2d batches and user pointer draws
    PZ_Textures,        // finding and uploading textures
    PZ_BackendDraw,     // port::gfx::Draw
    PZ_GlProgram,
    PZ_GlState,
    PZ_GlUniforms,
    PZ_GlTextures,
    PZ_GlVertices,
    PZ_GlDraw,
    PZ_Movie,
    PZ_ActorTick,       // AActor::Tick, each actor
    PZ_Physics,         // AActor::performPhysics
    PZ_MoveActor,       // ULevel::MoveActor
    PZ_LineCheck,       // single and multi line checks
    PZ_Script,          // UObject::ProcessEvent, native code calling script
    PZ_Animation,       // animation updates
    PZ_ControllerTick,  // AController::Tick and APlayerController::Tick, which skip AActor::Tick
    PZ_EmitterTick,     // AEmitter::Tick after the actor tick
    PZ_LevelHash,       // collision hash tick
    PZ_LevelTime,       // UpdateTime
    PZ_LevelActors,     // the actor loops
    PZ_LevelNet,        // net and demo flush
    PZ_LevelCleanup,    // KEndLevelTick, mem marks and CleanupDestroyed
    PZ_RenderWait,      // the game thread waiting for the render thread
    PZ_Record,          // the game thread recording a backend call
    PZ_Replay,          // the render thread replaying recorded calls
    PZ_Job,             // a worker running a job
    PZ_JobWait,         // waiting for jobs to finish
    PZ_StateCode,       // AActor::ProcessState, state code and latent actions
    PZ_TickSpecial,     // AActor::TickSpecial
    PZ_Attachments,     // UpdateAttachments
    PZ_Timers,          // UpdateTimers
    PZ_FillMatrix,      // the draw's matrix and blank state
    PZ_FillCubes,       // cubemaps and env maps of a draw state
    PZ_Encroach,        // ULevel::CheckEncroachment
    PZ_MoveHash,        // a move taking the actor out of and back into the collision octree
    PZ_MoveTouch,       // a move's touch and untouch tests
    PZ_PointRegion,     // UModel::PointRegion
    PZ_BotDecide,       // ACTBot::DecideNextState
    PZ_BotState,        // the bot's current state update and its goals
    PZ_BotCombat,       // ACTBot::UpdateCombat
    PZ_BotGestures,     // ACTBot::UpdateGestures
    PZ_PlayerInput,     // UViewport::ReadInput in the player controller's tick
    PZ_ReflexGoals,     // ACTBot reflex goals
    PZ_FocusRotation,   // AController::Tick turning the pawn to its focus
    PZ_AudioUpdate,     // UAudioSubsystem::Update in the frame's draw
    PZ_AudioAmbients,   // its ambient sound search
    PZ_AudioSources,    // its per source updates
    PZ_AudioPlatform,   // the port's own per frame audio work
    PZ_LineBsp,         // a line check against the level's bsp
    PZ_LineTerrain,     // against terrain
    PZ_LineOctree,      // the walk of the collision octree
    PZ_LineStaticMesh,  // a static mesh's collision tree
    PZ_LineMesh,        // a vertex or skeletal mesh
    PZ_LineModel,       // a mover's or collision model's bsp
    PZ_LineCylinder,    // a collision cylinder
    PZ_PointCheck,      // ULevel::SinglePointCheck and EncroachingWorldGeometry
    PZ_NameLookup,      // an FName made from text, which hashes and searches the name table
    PZ_FindObject,      // UObject::StaticFindObject by text
    PZ_LoadObject,      // UObject::StaticLoadObject and StaticLoadClass
    PZ_Pose,            // USkeletalMeshInstance::ApplyAnimation, posing a skeleton (tagged by mesh)
    PZ_LightUpdate,     // FDynamicLight::Update in the frame's gather (tagged by the light's actor class)
    PZ_SpawnActor,      // ULevel::SpawnActor, its script events included (tagged by class)
    PZ_DestroyActor,    // ULevel::DestroyActor (tagged by class)
    PZ_AudioMusic,      // the audio update's iMUSE tick
    PZ_AudioListener,   // its listener, environment and environmental audio
    PZ_AudioPriority,   // its per source base update and priority sort
    PZ_AudioPlay,       // a port voice starting: its wave read from the cache or the card, and the mixer handover
    PZ_ScriptNative,    // an engine or game native with a fixed index called from script (tagged by its name)
    PZ_ActorLights,     // an actor's light pick across its leaves in RenderActorData
    PZ_ActorProjectors, // its projector pick across its leaves
    PZ_DecoLayers,      // terrain decoration layers
    PZ_ProjectedShadows,// FlushProjectedShadows
    PZ_ChildScenes,     // a level's child views (sky, mirrors, warp zones)
    PZ_PoseChannels,    // a pose's animation channels sampled and blended
    PZ_PoseBones,       // a pose's bones chained to mesh space, with directors and bounds
    PZ_KeaSetup,        // kea's per step setup: inverse inertias, jacobian times mass, right hand side
    PZ_KeaFactor,       // kea's matrix built from the jacobian and factorised
    PZ_KeaLcp,          // kea's lcp solve
    PZ_KeaForces,       // kea's constraint forces and accelerations, and the integration
    PZ_SkelFrame,       // a skeletal actor's render: GetFrame, the pose it needs for this draw
    PZ_SkelLighting,    // its lights and ambient
    PZ_SkelStreams,     // its dynamic vertex buffer and SetVertexStreams
    PZ_SkelMaterial,    // each section's GetMaterial, SortsNearView and SetMaterial
    PZ_SkelIndices,     // SetIndexBuffer: reading and keeping an index buffer
    PZ_IndexGather,     // DrawPrimitive's copy of the draw's indices into 32 bit
    PZ_IndexRange,      // the lowest and highest vertex of those indices, and the rebase
    PZ_IndexConvert,    // SubmitHw's primitive conversion
    PZ_VkRing,          // Vulkan Draw: making room in the ring
    PZ_VkSetup,         // Vulkan Draw: textures, target, pipeline
    PZ_VkCopy,          // Vulkan Draw: stream and index copies into the ring
    PZ_VkBuild,         // Vulkan Draw: uniforms, bindings
    PZ_VkRecord,        // Vulkan Draw: descriptor set, state and the draw command
    PZ_Count
};

// threads with their own zone stack and report line; the thread that first enters a zone is the game thread
enum EPortProfileThread { PT_Game, PT_Render, PT_Worker, PT_Count };
// names the calling thread's stack; call before its first zone
void PortProfileThread(EPortProfileThread Thread);

// enter and leave a zone; zones nest
void PortZoneEnter(EPortZone Zone);
// a zone with two name indices saying whose it is (a class and a function, say); the game thread's samples are
// also counted by the innermost tagged zone of each kind
void PortZoneEnterTagged(EPortZone Zone, int TagA, int TagB);
void PortZoneLeave();
// the last few seconds as log lines, when there is a new report; the caller logs them from the game thread
bool PortProfileReport(char* Out, int OutSize);
// every 30 s, the game thread's time by tag for each tagged zone kind, names looked up with Namer; false between reports
bool PortProfileTagReport(char* Out, int OutSize, const char* (*Namer)(int));
// what the profiler writes, from the DELTASQUAD_PROFILE environment variable: unset or 0 is nothing (the sampler does not even
// start), "spikes" is only the lines about long frames, anything else (1) is everything: the 5 s and 30 s reports and the notes.
// PortProfileOpen opens profile.log for a note or report, or gives null when that is off; Spikes says it is a spike line
int PortProfileLevel();
FILE* PortProfileOpen(const char* Mode, bool Spikes = false);
// frame spikes: the game calls PortProfileFrameStart once a frame; a frame much longer than the recent ones is described in a line
// (its time by zone, by mesh or actor, and the card waits in it), logged by the game thread. false when there is none.
void PortProfileFrameStart();
bool PortProfileSpikeReport(char* Out, int OutSize, const char* (*Namer)(int));
// the backend counts its waits for the card, with the time spent in them
extern std::atomic<unsigned> GPortFlushCount, GPortRingFlushCount, GPortFlushMicros;
// run by the sampler thread when it starts, so the port can pin it and name it
extern void (*GPortProfileThreadHook)();

// a zone only while the game runs: for code that also runs in static initializers, before the sampler may start
struct FPortZoneIf
{
    bool On;
    FPortZoneIf(bool Condition, EPortZone Zone) : On(Condition) { if (On) PortZoneEnter(Zone); }
    ~FPortZoneIf() { if (On) PortZoneLeave(); }
};

struct FPortZone
{
    explicit FPortZone(EPortZone Zone) { PortZoneEnter(Zone); }
    FPortZone(EPortZone Zone, int TagA, int TagB) { PortZoneEnterTagged(Zone, TagA, TagB); }
    ~FPortZone() { PortZoneLeave(); }
};
