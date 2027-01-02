#pragma once

// A feature as the plugin core sees it: one object with a method for each game event it may act on. A mod puts its
// features in one list per event, in the order they act (FeatureLists, Mod.h), so a method runs only for a feature in
// that event's list. FreelancerMod runs the lists from its detours (src/core/FeatureRun.h).
//
// Threads: the scene events and the frame are the game thread's; pins, activated entities and sent events come on any
// thread; Draw is the render thread's; Restore runs in ~FreelancerMod.
//
// Guards: a throw from OnSceneLoad, OnSceneClear or OnFrame is logged and skips the rest of that event's list and of
// the core's own work in it. Nothing catches one from the other methods: those must catch everything themselves.

#include <Glacier/ZEntity.h>
#include <Glacier/ZObject.h>
#include <Glacier/ZScene.h>

#include <cstdint>
#include <string>

class EventText;

// A scene about to load: LoadScene, or a restart (a scene cleared and loaded again without a LoadScene, seen at its
// eLoading_AssetsLoaded). pro.repo is resident, and the scene's entities are not built yet.
struct SceneLoad {
    ZEntitySceneContext* context;
    // The scene as recorded (FreelancerMod::Scene and Type).
    const std::string& scene;
    const std::string& type;
    bool restart;
    const char* when; // for the log: "LoadScene" or "restart (eLoading_AssetsLoaded)"
};

struct SceneClear {
    ZEntitySceneContext* context = nullptr; // may be null
    // The clear is the old scene's, after the new one's LoadScene: what that load set up stays.
    bool loadPending = false;
};

class Feature {
public:
    virtual ~Feature() = default;

    virtual void OnSceneLoad(const SceneLoad&) {}
    // Every loading stage. The context may be null.
    virtual void OnStage(ZEntitySceneContext*, ESceneLoadingStage) {}
    virtual void OnSceneClear(const SceneClear&) {}
    // Every play-mode frame, with the game seconds passed.
    virtual void OnFrame(double) {}

    // Asked before each pin call, for every signal in the game: one relaxed load at most.
    virtual bool OutputPinsOn() const { return false; }
    virtual bool InputPinsOn() const { return false; }
    // True blocks the signal: the engine skips the pin and its connections, and the features after this one don't see
    // it.
    virtual bool OnOutputPin(ZEntityRef, uint32_t, const ZObjectRef&) { return false; }
    virtual bool OnInputPin(ZEntityRef, uint32_t, const ZObjectRef&) { return false; }

    // Asked before each OnActivateEntity, for every entity the game activates: one relaxed load at most.
    virtual bool ActivationsOn() const { return false; }
    // An entity about to be activated: its properties are set, and the engine's own activation runs after this. It can't
    // be blocked.
    virtual void OnActivateEntity(const ZEntityRef*) {}

    // A game event sent (its index and its text, serialized when first read).
    virtual void OnEvent(uint32_t, const EventText&) {}
    // On screen, menu open or not.
    virtual void Draw() {}
    // The mod unloads: puts back the values still patched. The argument is for the log.
    virtual void Restore(const char*) {}
};
