// port: a sampling profiler. the game thread only keeps a stack of zone numbers (two stores per zone); another
// thread looks at it about once a millisecond, so zones cost next to nothing and can sit around small things.
#pragma once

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
    PZ_Count
};

// threads with their own zone stack and report line; the thread that first enters a zone is the game thread
enum EPortProfileThread { PT_Game, PT_Render, PT_Worker, PT_Count };
// names the calling thread's stack; call before its first zone
void PortProfileThread(EPortProfileThread Thread);

// enter and leave a zone; zones nest
void PortZoneEnter(EPortZone Zone);
void PortZoneLeave();
// the last few seconds as log lines, when there is a new report; the caller logs them from the game thread
bool PortProfileReport(char* Out, int OutSize);

struct FPortZone
{
    explicit FPortZone(EPortZone Zone) { PortZoneEnter(Zone); }
    ~FPortZone() { PortZoneLeave(); }
};
