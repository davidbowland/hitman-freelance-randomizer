#pragma once

// Features made from one call, for a mod's lists: a handler that needs something of the mod's besides the event (the
// scene's seed, another feature's answer), or a feature's second act in an event with others between. Each acts on one
// event, so it belongs in that event's list only.
//
// The calls are kept by type, not in a std::function, so an unarmed pin costs one virtual call like any feature's.

#include "Feature.h"

#include <memory>
#include <utility>
#include <vector>

class FeatureSteps {
public:
    // p_Run(const SceneLoad&), for the load and restart lists.
    template <class Run>
    Feature* OnSceneLoad(Run p_Run) {
        struct Step final : Feature {
            explicit Step(Run p_Call) : run(std::move(p_Call)) {}
            void OnSceneLoad(const SceneLoad& p_Load) override { run(p_Load); }
            Run run;
        };
        return Add<Step>(std::move(p_Run));
    }

    // p_Run(ZEntitySceneContext*, ESceneLoadingStage)
    template <class Run>
    Feature* OnStage(Run p_Run) {
        struct Step final : Feature {
            explicit Step(Run p_Call) : run(std::move(p_Call)) {}
            void OnStage(ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage) override {
                run(p_Context, p_Stage);
            }
            Run run;
        };
        return Add<Step>(std::move(p_Run));
    }

    // p_Run(const SceneClear&)
    template <class Run>
    Feature* OnSceneClear(Run p_Run) {
        struct Step final : Feature {
            explicit Step(Run p_Call) : run(std::move(p_Call)) {}
            void OnSceneClear(const SceneClear& p_Clear) override { run(p_Clear); }
            Run run;
        };
        return Add<Step>(std::move(p_Run));
    }

    // p_Run(double)
    template <class Run>
    Feature* OnFrame(Run p_Run) {
        struct Step final : Feature {
            explicit Step(Run p_Call) : run(std::move(p_Call)) {}
            void OnFrame(double p_Dt) override { run(p_Dt); }
            Run run;
        };
        return Add<Step>(std::move(p_Run));
    }

    // p_On(): OutputPinsOn's answer. p_Run(ZEntityRef, uint32_t, const ZObjectRef&): true blocks.
    template <class On, class Run>
    Feature* OnOutputPin(On p_On, Run p_Run) {
        struct Step final : Feature {
            Step(On p_Armed, Run p_Call) : on(std::move(p_Armed)), run(std::move(p_Call)) {}
            bool OutputPinsOn() const override { return on(); }
            bool OnOutputPin(ZEntityRef p_Entity, uint32_t p_PinId, const ZObjectRef& p_Data) override {
                return run(p_Entity, p_PinId, p_Data);
            }
            On on;
            Run run;
        };
        return Add<Step>(std::move(p_On), std::move(p_Run));
    }

    // p_On(): ActivationsOn's answer. p_Run(const ZEntityRef*)
    template <class On, class Run>
    Feature* OnActivateEntity(On p_On, Run p_Run) {
        struct Step final : Feature {
            Step(On p_Armed, Run p_Call) : on(std::move(p_Armed)), run(std::move(p_Call)) {}
            bool ActivationsOn() const override { return on(); }
            void OnActivateEntity(const ZEntityRef* p_Entity) override { run(p_Entity); }
            On on;
            Run run;
        };
        return Add<Step>(std::move(p_On), std::move(p_Run));
    }

    // p_Run(uint32_t, const EventText&)
    template <class Run>
    Feature* OnEvent(Run p_Run) {
        struct Step final : Feature {
            explicit Step(Run p_Call) : run(std::move(p_Call)) {}
            void OnEvent(uint32_t p_EventIndex, const EventText& p_Event) override { run(p_EventIndex, p_Event); }
            Run run;
        };
        return Add<Step>(std::move(p_Run));
    }

    // p_Run(const char*)
    template <class Run>
    Feature* Restore(Run p_Run) {
        struct Step final : Feature {
            explicit Step(Run p_Call) : run(std::move(p_Call)) {}
            void Restore(const char* p_When) override { run(p_When); }
            Run run;
        };
        return Add<Step>(std::move(p_Run));
    }

private:
    template <class Step, class... Args>
    Feature* Add(Args&&... p_Args) {
        return m_Steps.emplace_back(std::make_unique<Step>(std::forward<Args>(p_Args)...)).get();
    }

    std::vector<std::unique_ptr<Feature>> m_Steps;
};
