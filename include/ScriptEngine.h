#pragma once

#include <string>
#include <utility>
#include <vector>

#include "Registry.h"
#include "Entity.h"
#include "AudioSystem.h"

struct ScriptContext {
    Registry* registry = nullptr;
    std::vector<Particle>* particles = nullptr;
    AudioSystem* audio = nullptr;
    PlayStats* playStats = nullptr;
    float dt = 0.0f;
    float totalTime = 0.0f;
};

namespace ScriptEngine {
    void UpdateAll(ScriptContext& ctx);
    void ResetAll(Registry& registry);
    bool Validate(const std::string& sourceCode, std::string& outError);
    std::vector<std::string> ListScriptFiles(const std::string& dir = "scripts");
    bool SaveScriptFile(const std::string& path, const std::string& sourceCode);
    bool LoadScriptFile(const std::string& path, std::string& outSourceCode);
    std::vector<std::pair<std::string, std::string>> GetBuiltInSnippets();
}
