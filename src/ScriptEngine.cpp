#include "ScriptEngine.h"
#include "Input.h"
#include "Logger.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <string>
#include <system_error>
#include <unordered_map>
#include <utility>
#include <vector>

namespace fs = std::filesystem;

namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr std::size_t kMaxScriptParticles = 4000u;
constexpr int kMaxRecursionDepth = 64;

// Per-entity captured starting coordinates (cleared on ResetAll).
std::unordered_map<EntityID, std::pair<float, float>>& OriginStorage() {
    static std::unordered_map<EntityID, std::pair<float, float>> origins;
    return origins;
}

std::uint32_t& BurstRngState() {
    static std::uint32_t state = 0x5C12B007u;
    return state;
}

float NextBurstRand01() {
    std::uint32_t& x = BurstRngState();
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return static_cast<float>(x & 0x00FFFFFFu) / 16777215.0f;
}

std::string ToLowerStr(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return s;
}

std::string ToUpperStr(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
        return static_cast<char>(std::toupper(c));
    });
    return s;
}

std::string FormatNumber(float v) {
    std::ostringstream oss;
    oss << std::setprecision(5) << v;
    return oss.str();
}

enum class KeyQueryResult {
    Valid,
    Invalid
};

KeyQueryResult QueryKeyState(const std::string& rawName, bool pressedOnly, bool& outActive) {
    outActive = false;
    const std::string key = ToUpperStr(rawName);
    if (key.empty()) {
        return KeyQueryResult::Invalid;
    }

    auto check = [pressedOnly](SDL_Scancode sc) -> bool {
        return pressedOnly ? Input::IsKeyPressed(sc) : Input::IsKeyDown(sc);
    };

    if (key.size() == 1u) {
        const char c = key[0];
        if (c >= 'A' && c <= 'Z') {
            outActive = check(static_cast<SDL_Scancode>(SDL_SCANCODE_A + (c - 'A')));
            return KeyQueryResult::Valid;
        }
        if (c >= '1' && c <= '9') {
            outActive = check(static_cast<SDL_Scancode>(SDL_SCANCODE_1 + (c - '1')));
            return KeyQueryResult::Valid;
        }
        if (c == '0') {
            outActive = check(SDL_SCANCODE_0);
            return KeyQueryResult::Valid;
        }
        return KeyQueryResult::Invalid;
    }

    if (key == "SPACE")  { outActive = check(SDL_SCANCODE_SPACE); return KeyQueryResult::Valid; }
    if (key == "LEFT")   { outActive = check(SDL_SCANCODE_LEFT);  return KeyQueryResult::Valid; }
    if (key == "RIGHT")  { outActive = check(SDL_SCANCODE_RIGHT); return KeyQueryResult::Valid; }
    if (key == "UP")     { outActive = check(SDL_SCANCODE_UP);    return KeyQueryResult::Valid; }
    if (key == "DOWN")   { outActive = check(SDL_SCANCODE_DOWN);  return KeyQueryResult::Valid; }
    if (key == "SHIFT") {
        outActive = check(SDL_SCANCODE_LSHIFT) || check(SDL_SCANCODE_RSHIFT);
        return KeyQueryResult::Valid;
    }
    if (key == "LSHIFT") { outActive = check(SDL_SCANCODE_LSHIFT); return KeyQueryResult::Valid; }
    if (key == "RSHIFT") { outActive = check(SDL_SCANCODE_RSHIFT); return KeyQueryResult::Valid; }
    if (key == "CTRL") {
        outActive = check(SDL_SCANCODE_LCTRL) || check(SDL_SCANCODE_RCTRL);
        return KeyQueryResult::Valid;
    }
    if (key == "LCTRL")  { outActive = check(SDL_SCANCODE_LCTRL); return KeyQueryResult::Valid; }
    if (key == "RCTRL")  { outActive = check(SDL_SCANCODE_RCTRL); return KeyQueryResult::Valid; }
    if (key == "ALT") {
        outActive = check(SDL_SCANCODE_LALT) || check(SDL_SCANCODE_RALT);
        return KeyQueryResult::Valid;
    }
    if (key == "ENTER" || key == "RETURN") { outActive = check(SDL_SCANCODE_RETURN); return KeyQueryResult::Valid; }
    if (key == "ESC" || key == "ESCAPE")   { outActive = check(SDL_SCANCODE_ESCAPE); return KeyQueryResult::Valid; }
    if (key == "TAB")                      { outActive = check(SDL_SCANCODE_TAB);    return KeyQueryResult::Valid; }

    return KeyQueryResult::Invalid;
}

void EmitScriptBurst(std::vector<Particle>& particles, float x, float y) {
    constexpr int kCount = 14;
    constexpr float cStart[3] = {1.00f, 0.92f, 0.34f};
    constexpr float cEnd[3]   = {0.98f, 0.30f, 0.14f};

    for (int i = 0; i < kCount; ++i) {
        if (particles.size() >= kMaxScriptParticles) {
            break;
        }
        const float angle = NextBurstRand01() * (2.0f * kPi);
        const float speed = 0.8f + NextBurstRand01() * 1.9f;
        const float maxLife = 0.35f + NextBurstRand01() * 0.45f;

        Particle p;
        p.x = x;
        p.y = y;
        p.vx = std::cos(angle) * speed;
        p.vy = std::sin(angle) * speed;
        p.life = maxLife;
        p.maxLife = maxLife;
        p.sizeStart = 0.075f;
        p.sizeEnd = 0.012f;
        p.size = p.sizeStart;
        p.gravity = -1.6f;
        for (int c = 0; c < 3; ++c) {
            p.colorStart[c] = cStart[c];
            p.colorEnd[c] = cEnd[c];
            p.color[c] = cStart[c];
        }
        particles.push_back(p);
    }
}

enum class TokenKind {
    EndOfLine,
    Number,
    String,
    Ident,
    Plus,
    Minus,
    Star,
    Slash,
    Percent,
    LParen,
    RParen,
    Comma,
    Colon,
    Semicolon,
    Assign,
    PlusAssign,
    MinusAssign,
    StarAssign,
    SlashAssign,
    Eq,
    Neq,
    Lt,
    Lte,
    Gt,
    Gte,
    AndAnd,
    OrOr,
    Bang
};

struct Token {
    TokenKind kind = TokenKind::EndOfLine;
    std::string text;
    float numVal = 0.0f;
};

bool TokenizeLine(const std::string& line, std::vector<Token>& outTokens, std::string& outError) {
    outTokens.clear();
    const std::size_t n = line.size();
    std::size_t i = 0;

    while (i < n) {
        const char ch = line[i];

        if (ch == ' ' || ch == '\t' || ch == '\r') {
            ++i;
            continue;
        }

        // Line comments (# ... or // ...)
        if (ch == '#' || (ch == '/' && i + 1u < n && line[i + 1u] == '/')) {
            break;
        }

        // String literal
        if (ch == '"') {
            ++i;
            std::string val;
            bool closed = false;
            while (i < n) {
                const char sc = line[i++];
                if (sc == '"') {
                    closed = true;
                    break;
                }
                if (sc == '\\' && i < n) {
                    const char esc = line[i++];
                    switch (esc) {
                        case 'n':  val.push_back('\n'); break;
                        case 't':  val.push_back('\t'); break;
                        case '\\': val.push_back('\\'); break;
                        case '"':  val.push_back('"');  break;
                        default:   val.push_back(esc);  break;
                    }
                } else {
                    val.push_back(sc);
                }
            }
            if (!closed) {
                outError = "Unterminated string literal";
                return false;
            }
            outTokens.push_back(Token{TokenKind::String, std::move(val), 0.0f});
            continue;
        }

        // Number literal (digits or .digit)
        if (std::isdigit(static_cast<unsigned char>(ch)) ||
            (ch == '.' && i + 1u < n && std::isdigit(static_cast<unsigned char>(line[i + 1u])))) {
            const std::size_t start = i;
            bool sawDot = false;
            while (i < n) {
                const char nc = line[i];
                if (std::isdigit(static_cast<unsigned char>(nc))) {
                    ++i;
                } else if (nc == '.' && !sawDot) {
                    sawDot = true;
                    ++i;
                } else {
                    break;
                }
            }
            // Optional scientific notation exponent (e.g. 1e-3)
            if (i < n && (line[i] == 'e' || line[i] == 'E')) {
                std::size_t expPos = i + 1u;
                if (expPos < n && (line[expPos] == '+' || line[expPos] == '-')) {
                    ++expPos;
                }
                if (expPos < n && std::isdigit(static_cast<unsigned char>(line[expPos]))) {
                    i = expPos;
                    while (i < n && std::isdigit(static_cast<unsigned char>(line[i]))) {
                        ++i;
                    }
                }
            }
            const std::string numText = line.substr(start, i - start);
            char* endPtr = nullptr;
            const float parsed = std::strtof(numText.c_str(), &endPtr);
            if (!endPtr || static_cast<std::size_t>(endPtr - numText.c_str()) != numText.size() || !std::isfinite(parsed)) {
                outError = "Invalid numeric literal '" + numText + "'";
                return false;
            }
            outTokens.push_back(Token{TokenKind::Number, numText, parsed});
            continue;
        }

        // Identifier (including dotted property access such as pos.x or light.intensity)
        if (std::isalpha(static_cast<unsigned char>(ch)) || ch == '_') {
            const std::size_t start = i;
            while (i < n && (std::isalnum(static_cast<unsigned char>(line[i])) || line[i] == '_')) {
                ++i;
            }
            if (i < n && line[i] == '.') {
                if (i + 1u >= n || !(std::isalpha(static_cast<unsigned char>(line[i + 1u])) || line[i + 1u] == '_')) {
                    outError = "Expected property name after '.'";
                    return false;
                }
                ++i;
                while (i < n && (std::isalnum(static_cast<unsigned char>(line[i])) || line[i] == '_')) {
                    ++i;
                }
            }
            outTokens.push_back(Token{TokenKind::Ident, line.substr(start, i - start), 0.0f});
            continue;
        }

        // Two-character operators
        if (i + 1u < n) {
            const char next = line[i + 1u];
            if (ch == '+' && next == '=') { outTokens.push_back({TokenKind::PlusAssign,  "+=", 0.0f}); i += 2u; continue; }
            if (ch == '-' && next == '=') { outTokens.push_back({TokenKind::MinusAssign, "-=", 0.0f}); i += 2u; continue; }
            if (ch == '*' && next == '=') { outTokens.push_back({TokenKind::StarAssign,  "*=", 0.0f}); i += 2u; continue; }
            if (ch == '/' && next == '=') { outTokens.push_back({TokenKind::SlashAssign, "/=", 0.0f}); i += 2u; continue; }
            if (ch == '=' && next == '=') { outTokens.push_back({TokenKind::Eq,          "==", 0.0f}); i += 2u; continue; }
            if (ch == '!' && next == '=') { outTokens.push_back({TokenKind::Neq,         "!=", 0.0f}); i += 2u; continue; }
            if (ch == '<' && next == '=') { outTokens.push_back({TokenKind::Lte,         "<=", 0.0f}); i += 2u; continue; }
            if (ch == '>' && next == '=') { outTokens.push_back({TokenKind::Gte,         ">=", 0.0f}); i += 2u; continue; }
            if (ch == '&' && next == '&') { outTokens.push_back({TokenKind::AndAnd,      "&&", 0.0f}); i += 2u; continue; }
            if (ch == '|' && next == '|') { outTokens.push_back({TokenKind::OrOr,        "||", 0.0f}); i += 2u; continue; }
        }

        // Single-character operators and delimiters
        switch (ch) {
            case '+': outTokens.push_back({TokenKind::Plus,      "+", 0.0f}); ++i; break;
            case '-': outTokens.push_back({TokenKind::Minus,     "-", 0.0f}); ++i; break;
            case '*': outTokens.push_back({TokenKind::Star,      "*", 0.0f}); ++i; break;
            case '/': outTokens.push_back({TokenKind::Slash,     "/", 0.0f}); ++i; break;
            case '%': outTokens.push_back({TokenKind::Percent,   "%", 0.0f}); ++i; break;
            case '(': outTokens.push_back({TokenKind::LParen,    "(", 0.0f}); ++i; break;
            case ')': outTokens.push_back({TokenKind::RParen,    ")", 0.0f}); ++i; break;
            case ',': outTokens.push_back({TokenKind::Comma,     ",", 0.0f}); ++i; break;
            case ':': outTokens.push_back({TokenKind::Colon,     ":", 0.0f}); ++i; break;
            case ';': outTokens.push_back({TokenKind::Semicolon, ";", 0.0f}); ++i; break;
            case '=': outTokens.push_back({TokenKind::Assign,    "=", 0.0f}); ++i; break;
            case '<': outTokens.push_back({TokenKind::Lt,        "<", 0.0f}); ++i; break;
            case '>': outTokens.push_back({TokenKind::Gt,        ">", 0.0f}); ++i; break;
            case '!': outTokens.push_back({TokenKind::Bang,      "!", 0.0f}); ++i; break;
            default:
                outError = std::string("Unexpected character '") + ch + "'";
                return false;
        }
    }

    outTokens.push_back(Token{TokenKind::EndOfLine, "", 0.0f});
    return true;
}

struct Value {
    bool isString = false;
    float num = 0.0f;
    std::string str;

    static Value Number(float v) {
        Value out;
        out.isString = false;
        out.num = std::isfinite(v) ? v : 0.0f;
        return out;
    }

    static Value String(std::string s) {
        Value out;
        out.isString = true;
        out.str = std::move(s);
        return out;
    }
};

enum class VarAccess {
    Unknown,
    ReadOnly,
    ReadWrite
};

VarAccess ClassifyVariable(const std::string& name) {
    // Writable entity / script properties
    if (name == "x" || name == "pos.x" ||
        name == "y" || name == "pos.y" ||
        name == "rot" || name == "rotation" ||
        name == "sx" || name == "scale.x" ||
        name == "sy" || name == "scale.y" ||
        name == "vx" || name == "vel.x" ||
        name == "vy" || name == "vel.y" ||
        name == "alpha" ||
        name == "r" || name == "color.r" ||
        name == "g" || name == "color.g" ||
        name == "b" || name == "color.b" ||
        name == "light.intensity" ||
        name == "light.radius" ||
        name == "varA" || name == "varB" || name == "timer") {
        return VarAccess::ReadWrite;
    }

    // Read-only runtime & mathematical constants
    if (name == "dt" || name == "time" ||
        name == "originX" || name == "originY" ||
        name == "pi" || name == "true" || name == "false") {
        return VarAccess::ReadOnly;
    }

    return VarAccess::Unknown;
}

struct ExecEnv {
    ScriptContext* ctx = nullptr;
    EntityID entity = kNullEntity;
    ScriptComponent* script = nullptr;
    float originX = 0.0f;
    float originY = 0.0f;
    bool validateOnly = false;
    bool destroyedSelf = false;
};

float ReadVariable(const ExecEnv& env, const std::string& name) {
    if (name == "pi")    return kPi;
    if (name == "true")  return 1.0f;
    if (name == "false") return 0.0f;

    if (env.validateOnly || !env.ctx || !env.ctx->registry || !env.script) {
        return 0.0f;
    }

    if (name == "dt")      return env.ctx->dt;
    if (name == "time")    return env.ctx->totalTime;
    if (name == "originX") return env.originX;
    if (name == "originY") return env.originY;
    if (name == "varA")    return env.script->varA;
    if (name == "varB")    return env.script->varB;
    if (name == "timer")   return env.script->timer;

    Registry& reg = *env.ctx->registry;
    const EntityID id = env.entity;

    if (name == "x" || name == "pos.x") {
        return reg.transforms.Has(id) ? reg.transforms.Get(id).x : 0.0f;
    }
    if (name == "y" || name == "pos.y") {
        return reg.transforms.Has(id) ? reg.transforms.Get(id).y : 0.0f;
    }
    if (name == "rot" || name == "rotation") {
        return reg.transforms.Has(id) ? reg.transforms.Get(id).rotation : 0.0f;
    }
    if (name == "sx" || name == "scale.x") {
        return reg.transforms.Has(id) ? reg.transforms.Get(id).sx : 1.0f;
    }
    if (name == "sy" || name == "scale.y") {
        return reg.transforms.Has(id) ? reg.transforms.Get(id).sy : 1.0f;
    }
    if (name == "vx" || name == "vel.x") {
        return reg.physics.Has(id) ? reg.physics.Get(id).vx : 0.0f;
    }
    if (name == "vy" || name == "vel.y") {
        return reg.physics.Has(id) ? reg.physics.Get(id).vy : 0.0f;
    }
    if (name == "alpha") {
        return reg.sprites.Has(id) ? reg.sprites.Get(id).alpha : 1.0f;
    }
    if (name == "r" || name == "color.r") {
        return reg.sprites.Has(id) ? reg.sprites.Get(id).color[0] : 1.0f;
    }
    if (name == "g" || name == "color.g") {
        return reg.sprites.Has(id) ? reg.sprites.Get(id).color[1] : 1.0f;
    }
    if (name == "b" || name == "color.b") {
        return reg.sprites.Has(id) ? reg.sprites.Get(id).color[2] : 1.0f;
    }
    if (name == "light.intensity") {
        return reg.lights.Has(id) ? reg.lights.Get(id).intensity : 0.0f;
    }
    if (name == "light.radius") {
        return reg.lights.Has(id) ? reg.lights.Get(id).radius : 0.0f;
    }
    return 0.0f;
}

void WriteVariable(ExecEnv& env, const std::string& name, float value) {
    if (env.validateOnly || !env.ctx || !env.ctx->registry || !env.script || !std::isfinite(value)) {
        return;
    }

    if (name == "varA")  { env.script->varA = value; return; }
    if (name == "varB")  { env.script->varB = value; return; }
    if (name == "timer") { env.script->timer = value; return; }

    Registry& reg = *env.ctx->registry;
    const EntityID id = env.entity;

    if (reg.transforms.Has(id)) {
        Transform& t = reg.transforms.Get(id);
        if (name == "x" || name == "pos.x")          { t.x = value; return; }
        if (name == "y" || name == "pos.y")          { t.y = value; return; }
        if (name == "rot" || name == "rotation")     { t.rotation = value; return; }
        if (name == "sx" || name == "scale.x")       { t.sx = value; return; }
        if (name == "sy" || name == "scale.y")       { t.sy = value; return; }
    }
    if (reg.physics.Has(id)) {
        Physics& p = reg.physics.Get(id);
        if (name == "vx" || name == "vel.x")         { p.vx = value; return; }
        if (name == "vy" || name == "vel.y")         { p.vy = value; return; }
    }
    if (reg.sprites.Has(id)) {
        Sprite& sp = reg.sprites.Get(id);
        if (name == "alpha")                         { sp.alpha = std::clamp(value, 0.0f, 1.0f); return; }
        if (name == "r" || name == "color.r")        { sp.color[0] = std::clamp(value, 0.0f, 1.0f); return; }
        if (name == "g" || name == "color.g")        { sp.color[1] = std::clamp(value, 0.0f, 1.0f); return; }
        if (name == "b" || name == "color.b")        { sp.color[2] = std::clamp(value, 0.0f, 1.0f); return; }
    }
    if (reg.lights.Has(id)) {
        Light2D& l = reg.lights.Get(id);
        if (name == "light.intensity")               { l.intensity = std::max(0.0f, value); return; }
        if (name == "light.radius")                  { l.radius = std::max(0.05f, value); return; }
    }
}

class LineParser {
public:
    LineParser(const std::vector<Token>& tokens, ExecEnv& env, bool executeEffects)
        : m_tokens(tokens), m_env(env), m_execute(executeEffects) {}

    bool ParseStatementList(int depth = 0) {
        if (depth > kMaxRecursionDepth) {
            return Fail("Maximum nesting depth exceeded");
        }
        while (Peek().kind != TokenKind::EndOfLine) {
            if (Peek().kind == TokenKind::Semicolon) {
                Advance();
                continue;
            }
            if (!ParseStatement(depth)) {
                return false;
            }
            if (Peek().kind == TokenKind::Semicolon) {
                Advance();
            } else if (Peek().kind != TokenKind::EndOfLine) {
                return Fail("Unexpected token '" + Peek().text + "'");
            }
        }
        return true;
    }

    const std::string& Error() const { return m_error; }

private:
    const Token& Peek(std::size_t offset = 0u) const {
        const std::size_t idx = m_pos + offset;
        if (idx >= m_tokens.size()) {
            return m_tokens.back();
        }
        return m_tokens[idx];
    }

    const Token& Advance() {
        const Token& cur = Peek();
        if (m_pos + 1u < m_tokens.size()) {
            ++m_pos;
        }
        return cur;
    }

    bool Fail(const std::string& msg) {
        if (m_error.empty()) {
            m_error = msg;
        }
        return false;
    }

    bool IsTruthy(const Value& v) const {
        if (v.isString) {
            return !v.str.empty();
        }
        return std::fabs(v.num) > 1e-6f;
    }

    bool ParseStatement(int depth) {
        if (depth > kMaxRecursionDepth) {
            return Fail("Maximum nesting depth exceeded");
        }

        const Token& tok = Peek();
        if (tok.kind != TokenKind::Ident) {
            return Fail("Expected statement, variable, or command, got '" + tok.text + "'");
        }

        // Conditional: if <cond> then <statement [; statement ...]>
        if (tok.text == "if") {
            Advance();
            Value cond;
            if (!ParseExpression(cond, depth + 1)) {
                return false;
            }
            if (Peek().kind != TokenKind::Ident || Peek().text != "then") {
                return Fail("Expected 'then' after 'if' condition");
            }
            Advance();
            if (Peek().kind == TokenKind::EndOfLine) {
                return Fail("Expected statement after 'then'");
            }

            const bool prevExecute = m_execute;
            m_execute = prevExecute && !m_env.validateOnly && IsTruthy(cond);
            // Parse the rest of the line (allows chained `;` statements inside `then`).
            const bool ok = ParseStatementList(depth + 1);
            m_execute = prevExecute;
            return ok;
        }

        // Command call: <ident>( ... )
        if (Peek(1u).kind == TokenKind::LParen) {
            return ParseCommandCall(depth + 1);
        }

        // Assignment: <var> (= | += | -= | *= | /=) <expr>
        const std::string varName = tok.text;
        const TokenKind op = Peek(1u).kind;
        if (op == TokenKind::Assign ||
            op == TokenKind::PlusAssign ||
            op == TokenKind::MinusAssign ||
            op == TokenKind::StarAssign ||
            op == TokenKind::SlashAssign) {
            const VarAccess access = ClassifyVariable(varName);
            if (access == VarAccess::Unknown) {
                return Fail("Unknown variable '" + varName + "'");
            }
            if (access == VarAccess::ReadOnly) {
                return Fail("Cannot assign to read-only variable '" + varName + "'");
            }

            Advance(); // varName
            Advance(); // op

            Value rhs;
            if (!ParseExpression(rhs, depth + 1)) {
                return false;
            }
            if (rhs.isString) {
                return Fail("Cannot assign string value to numeric property '" + varName + "'");
            }

            if (m_execute && !m_env.validateOnly && !m_env.destroyedSelf) {
                const float cur = ReadVariable(m_env, varName);
                float nextVal = rhs.num;
                if (op == TokenKind::PlusAssign)  nextVal = cur + rhs.num;
                if (op == TokenKind::MinusAssign) nextVal = cur - rhs.num;
                if (op == TokenKind::StarAssign)  nextVal = cur * rhs.num;
                if (op == TokenKind::SlashAssign) nextVal = (std::fabs(rhs.num) > 1e-8f) ? (cur / rhs.num) : 0.0f;
                WriteVariable(m_env, varName, nextVal);
            }
            return true;
        }

        return Fail("Expected assignment or command call after '" + varName + "'");
    }

    bool ParseArgList(std::vector<Value>& outArgs, int depth) {
        if (Peek().kind != TokenKind::LParen) {
            return Fail("Expected '('");
        }
        Advance(); // '('

        if (Peek().kind != TokenKind::RParen) {
            while (true) {
                Value arg;
                if (!ParseExpression(arg, depth + 1)) {
                    return false;
                }
                outArgs.push_back(std::move(arg));
                if (Peek().kind == TokenKind::Comma) {
                    Advance();
                    continue;
                }
                break;
            }
        }

        if (Peek().kind != TokenKind::RParen) {
            return Fail("Expected ')' in call");
        }
        Advance(); // ')'
        return true;
    }

    bool RequireNumericArgs(const std::string& fnName,
                            const std::vector<Value>& args,
                            std::size_t expectedCount) {
        if (args.size() != expectedCount) {
            return Fail("'" + fnName + "' expects " + std::to_string(expectedCount) +
                        " argument(s), got " + std::to_string(args.size()));
        }
        for (std::size_t i = 0; i < args.size(); ++i) {
            if (args[i].isString) {
                return Fail("'" + fnName + "' argument " + std::to_string(i + 1u) + " must be a number");
            }
        }
        return true;
    }

    bool ParseCommandCall(int depth) {
        const std::string cmd = Advance().text;
        std::vector<Value> args;
        if (!ParseArgList(args, depth + 1)) {
            return false;
        }

        const bool doRun = m_execute && !m_env.validateOnly && !m_env.destroyedSelf &&
                           m_env.ctx != nullptr && m_env.ctx->registry != nullptr;

        if (cmd == "rotate") {
            if (!RequireNumericArgs(cmd, args, 1u)) return false;
            if (doRun && m_env.ctx->registry->transforms.Has(m_env.entity)) {
                m_env.ctx->registry->transforms.Get(m_env.entity).rotation += args[0].num;
            }
            return true;
        }

        if (cmd == "move") {
            if (!RequireNumericArgs(cmd, args, 2u)) return false;
            if (doRun && m_env.ctx->registry->transforms.Has(m_env.entity)) {
                Transform& t = m_env.ctx->registry->transforms.Get(m_env.entity);
                t.x += args[0].num;
                t.y += args[1].num;
            }
            return true;
        }

        if (cmd == "set_pos") {
            if (!RequireNumericArgs(cmd, args, 2u)) return false;
            if (doRun && m_env.ctx->registry->transforms.Has(m_env.entity)) {
                Transform& t = m_env.ctx->registry->transforms.Get(m_env.entity);
                t.x = args[0].num;
                t.y = args[1].num;
            }
            return true;
        }

        if (cmd == "set_vel") {
            if (!RequireNumericArgs(cmd, args, 2u)) return false;
            if (doRun && m_env.ctx->registry->physics.Has(m_env.entity)) {
                Physics& p = m_env.ctx->registry->physics.Get(m_env.entity);
                p.vx = args[0].num;
                p.vy = args[1].num;
            }
            return true;
        }

        if (cmd == "play_sound") {
            if (args.empty() || args.size() > 3u) {
                return Fail("'play_sound' expects 1 to 3 arguments: (\"clip\"[, volume[, pitch]])");
            }
            if (!args[0].isString) {
                return Fail("'play_sound' argument 1 must be a clip name string");
            }
            for (std::size_t i = 1u; i < args.size(); ++i) {
                if (args[i].isString) {
                    return Fail("'play_sound' argument " + std::to_string(i + 1u) + " must be a number");
                }
            }
            if (doRun && m_env.ctx->audio) {
                const float vol = (args.size() >= 2u) ? args[1].num : 1.0f;
                const float pitch = (args.size() >= 3u) ? args[2].num : 1.0f;
                m_env.ctx->audio->PlayClip(args[0].str, vol, pitch, false, 0.0f);
            }
            return true;
        }

        if (cmd == "spawn_burst") {
            if (!RequireNumericArgs(cmd, args, 0u)) return false;
            if (doRun && m_env.ctx->particles) {
                const Transform wt = m_env.ctx->registry->GetWorldTransform(m_env.entity);
                EmitScriptBurst(*m_env.ctx->particles, wt.x, wt.y);
            }
            return true;
        }

        if (cmd == "add_score") {
            if (!RequireNumericArgs(cmd, args, 1u)) return false;
            if (doRun && m_env.ctx->playStats) {
                m_env.ctx->playStats->score += static_cast<int>(std::round(args[0].num));
            }
            return true;
        }

        if (cmd == "log") {
            if (args.size() != 1u) {
                return Fail("'log' expects 1 argument, got " + std::to_string(args.size()));
            }
            if (doRun) {
                const std::string msg = args[0].isString ? args[0].str : FormatNumber(args[0].num);
                Logger::Info(msg, "Script");
            }
            return true;
        }

        if (cmd == "destroy_self") {
            if (!RequireNumericArgs(cmd, args, 0u)) return false;
            if (doRun && m_env.ctx->registry->Exists(m_env.entity)) {
                m_env.ctx->registry->Active(m_env.entity) = false;
                m_env.destroyedSelf = true;
            }
            return true;
        }

        return Fail("Unknown command '" + cmd + "'");
    }

    // Precedence hierarchy: Or -> And -> Equality -> Comparison -> Additive -> Multiplicative -> Unary -> Primary
    bool ParseExpression(Value& out, int depth) {
        if (depth > kMaxRecursionDepth) {
            return Fail("Expression nesting too deep");
        }
        return ParseLogicalOr(out, depth + 1);
    }

    bool ParseLogicalOr(Value& out, int depth) {
        if (!ParseLogicalAnd(out, depth + 1)) {
            return false;
        }
        while (Peek().kind == TokenKind::OrOr) {
            Advance();
            Value rhs;
            if (!ParseLogicalAnd(rhs, depth + 1)) {
                return false;
            }
            out = Value::Number((IsTruthy(out) || IsTruthy(rhs)) ? 1.0f : 0.0f);
        }
        return true;
    }

    bool ParseLogicalAnd(Value& out, int depth) {
        if (!ParseEquality(out, depth + 1)) {
            return false;
        }
        while (Peek().kind == TokenKind::AndAnd) {
            Advance();
            Value rhs;
            if (!ParseEquality(rhs, depth + 1)) {
                return false;
            }
            out = Value::Number((IsTruthy(out) && IsTruthy(rhs)) ? 1.0f : 0.0f);
        }
        return true;
    }

    bool ParseEquality(Value& out, int depth) {
        if (!ParseComparison(out, depth + 1)) {
            return false;
        }
        while (Peek().kind == TokenKind::Eq || Peek().kind == TokenKind::Neq) {
            const TokenKind op = Advance().kind;
            Value rhs;
            if (!ParseComparison(rhs, depth + 1)) {
                return false;
            }
            if (out.isString != rhs.isString) {
                return Fail("Cannot compare string and number");
            }
            const bool equal = out.isString
                ? (out.str == rhs.str)
                : (std::fabs(out.num - rhs.num) <= 1e-6f);
            out = Value::Number((op == TokenKind::Eq ? equal : !equal) ? 1.0f : 0.0f);
        }
        return true;
    }

    bool ParseComparison(Value& out, int depth) {
        if (!ParseAdditive(out, depth + 1)) {
            return false;
        }
        while (Peek().kind == TokenKind::Lt || Peek().kind == TokenKind::Lte ||
               Peek().kind == TokenKind::Gt || Peek().kind == TokenKind::Gte) {
            const TokenKind op = Advance().kind;
            Value rhs;
            if (!ParseAdditive(rhs, depth + 1)) {
                return false;
            }
            if (out.isString || rhs.isString) {
                return Fail("Ordering comparison requires numeric operands");
            }
            bool res = false;
            if (op == TokenKind::Lt)  res = out.num < rhs.num;
            if (op == TokenKind::Lte) res = out.num <= rhs.num;
            if (op == TokenKind::Gt)  res = out.num > rhs.num;
            if (op == TokenKind::Gte) res = out.num >= rhs.num;
            out = Value::Number(res ? 1.0f : 0.0f);
        }
        return true;
    }

    bool ParseAdditive(Value& out, int depth) {
        if (!ParseMultiplicative(out, depth + 1)) {
            return false;
        }
        while (Peek().kind == TokenKind::Plus || Peek().kind == TokenKind::Minus) {
            const TokenKind op = Advance().kind;
            Value rhs;
            if (!ParseMultiplicative(rhs, depth + 1)) {
                return false;
            }
            if (op == TokenKind::Plus && (out.isString || rhs.isString)) {
                const std::string lhsStr = out.isString ? out.str : FormatNumber(out.num);
                const std::string rhsStr = rhs.isString ? rhs.str : FormatNumber(rhs.num);
                out = Value::String(lhsStr + rhsStr);
            } else {
                if (out.isString || rhs.isString) {
                    return Fail("Operator '-' requires numeric operands");
                }
                out = Value::Number(op == TokenKind::Plus ? (out.num + rhs.num) : (out.num - rhs.num));
            }
        }
        return true;
    }

    bool ParseMultiplicative(Value& out, int depth) {
        if (!ParseUnary(out, depth + 1)) {
            return false;
        }
        while (Peek().kind == TokenKind::Star ||
               Peek().kind == TokenKind::Slash ||
               Peek().kind == TokenKind::Percent) {
            const TokenKind op = Advance().kind;
            Value rhs;
            if (!ParseUnary(rhs, depth + 1)) {
                return false;
            }
            if (out.isString || rhs.isString) {
                return Fail("Multiplicative operator requires numeric operands");
            }
            if (op == TokenKind::Star) {
                out = Value::Number(out.num * rhs.num);
            } else if (op == TokenKind::Slash) {
                out = Value::Number(std::fabs(rhs.num) > 1e-8f ? (out.num / rhs.num) : 0.0f);
            } else {
                out = Value::Number(std::fabs(rhs.num) > 1e-8f ? std::fmod(out.num, rhs.num) : 0.0f);
            }
        }
        return true;
    }

    bool ParseUnary(Value& out, int depth) {
        if (depth > kMaxRecursionDepth) {
            return Fail("Expression nesting too deep");
        }
        if (Peek().kind == TokenKind::Minus) {
            Advance();
            if (!ParseUnary(out, depth + 1)) return false;
            if (out.isString) return Fail("Unary '-' requires a numeric operand");
            out = Value::Number(-out.num);
            return true;
        }
        if (Peek().kind == TokenKind::Plus) {
            Advance();
            if (!ParseUnary(out, depth + 1)) return false;
            if (out.isString) return Fail("Unary '+' requires a numeric operand");
            return true;
        }
        if (Peek().kind == TokenKind::Bang) {
            Advance();
            if (!ParseUnary(out, depth + 1)) return false;
            out = Value::Number(IsTruthy(out) ? 0.0f : 1.0f);
            return true;
        }
        return ParsePrimary(out, depth + 1);
    }

    bool ParsePrimary(Value& out, int depth) {
        const Token& tok = Peek();

        if (tok.kind == TokenKind::Number) {
            Advance();
            out = Value::Number(tok.numVal);
            return true;
        }

        if (tok.kind == TokenKind::String) {
            Advance();
            out = Value::String(tok.text);
            return true;
        }

        if (tok.kind == TokenKind::LParen) {
            Advance();
            if (!ParseExpression(out, depth + 1)) {
                return false;
            }
            if (Peek().kind != TokenKind::RParen) {
                return Fail("Expected closing ')'");
            }
            Advance();
            return true;
        }

        if (tok.kind == TokenKind::Ident) {
            if (Peek(1u).kind == TokenKind::LParen) {
                return ParseFunctionCall(out, depth + 1);
            }
            const std::string varName = Advance().text;
            if (ClassifyVariable(varName) == VarAccess::Unknown) {
                return Fail("Unknown variable '" + varName + "'");
            }
            out = Value::Number(ReadVariable(m_env, varName));
            return true;
        }

        return Fail("Expected expression, got '" + tok.text + "'");
    }

    bool ParseFunctionCall(Value& out, int depth) {
        const std::string fn = Advance().text;
        std::vector<Value> args;
        if (!ParseArgList(args, depth + 1)) {
            return false;
        }

        if (fn == "sin") {
            if (!RequireNumericArgs(fn, args, 1u)) return false;
            out = Value::Number(std::sin(args[0].num));
            return true;
        }
        if (fn == "cos") {
            if (!RequireNumericArgs(fn, args, 1u)) return false;
            out = Value::Number(std::cos(args[0].num));
            return true;
        }
        if (fn == "tan") {
            if (!RequireNumericArgs(fn, args, 1u)) return false;
            out = Value::Number(std::tan(args[0].num));
            return true;
        }
        if (fn == "abs") {
            if (!RequireNumericArgs(fn, args, 1u)) return false;
            out = Value::Number(std::fabs(args[0].num));
            return true;
        }
        if (fn == "sqrt") {
            if (!RequireNumericArgs(fn, args, 1u)) return false;
            out = Value::Number(std::sqrt(std::max(0.0f, args[0].num)));
            return true;
        }
        if (fn == "floor") {
            if (!RequireNumericArgs(fn, args, 1u)) return false;
            out = Value::Number(std::floor(args[0].num));
            return true;
        }
        if (fn == "min") {
            if (!RequireNumericArgs(fn, args, 2u)) return false;
            out = Value::Number(std::min(args[0].num, args[1].num));
            return true;
        }
        if (fn == "max") {
            if (!RequireNumericArgs(fn, args, 2u)) return false;
            out = Value::Number(std::max(args[0].num, args[1].num));
            return true;
        }
        if (fn == "clamp") {
            if (!RequireNumericArgs(fn, args, 3u)) return false;
            const float lo = std::min(args[1].num, args[2].num);
            const float hi = std::max(args[1].num, args[2].num);
            out = Value::Number(std::clamp(args[0].num, lo, hi));
            return true;
        }
        if (fn == "lerp") {
            if (!RequireNumericArgs(fn, args, 3u)) return false;
            out = Value::Number(args[0].num + (args[1].num - args[0].num) * args[2].num);
            return true;
        }
        if (fn == "key_down" || fn == "key_pressed") {
            if (args.size() != 1u || !args[0].isString) {
                return Fail("'" + fn + "' expects 1 string key name argument");
            }
            bool active = false;
            if (QueryKeyState(args[0].str, fn == "key_pressed", active) != KeyQueryResult::Valid) {
                return Fail("Unknown key name '" + args[0].str + "'");
            }
            out = Value::Number((!m_env.validateOnly && active) ? 1.0f : 0.0f);
            return true;
        }

        return Fail("Unknown function '" + fn + "'");
    }

    const std::vector<Token>& m_tokens;
    std::size_t m_pos = 0u;
    ExecEnv& m_env;
    bool m_execute = true;
    std::string m_error;
};

enum class Section {
    DefaultUpdate,
    OnStart,
    OnUpdate
};

bool RunScriptSource(const std::string& sourceCode,
                     ExecEnv& env,
                     bool runStartBlock,
                     bool runUpdateBlock,
                     std::string& outError) {
    outError.clear();
    Section currentSection = Section::DefaultUpdate;

    std::size_t lineStart = 0u;
    int lineNo = 0;
    const std::size_t totalLen = sourceCode.size();

    while (lineStart <= totalLen) {
        std::size_t lineEnd = sourceCode.find('\n', lineStart);
        if (lineEnd == std::string::npos) {
            lineEnd = totalLen;
        }
        ++lineNo;

        const std::string line = sourceCode.substr(lineStart, lineEnd - lineStart);
        lineStart = (lineEnd < totalLen) ? (lineEnd + 1u) : (totalLen + 1u);

        std::vector<Token> tokens;
        std::string lexErr;
        if (!TokenizeLine(line, tokens, lexErr)) {
            outError = "Line " + std::to_string(lineNo) + ": " + lexErr;
            return false;
        }

        // Empty or comment-only line
        if (tokens.size() <= 1u) {
            continue;
        }

        // Check for lifecycle labels: `on_start:` or `on_update:`
        if (tokens.size() >= 2u &&
            tokens[0].kind == TokenKind::Ident &&
            tokens[1].kind == TokenKind::Colon) {
            if (tokens[0].text == "on_start") {
                currentSection = Section::OnStart;
            } else if (tokens[0].text == "on_update") {
                currentSection = Section::OnUpdate;
            } else {
                outError = "Line " + std::to_string(lineNo) + ": Unknown label '" + tokens[0].text + ":' (expected 'on_start:' or 'on_update:')";
                return false;
            }

            if (tokens.size() == 3u && tokens[2].kind == TokenKind::EndOfLine) {
                continue;
            }
            // Allow inline statement immediately after label (e.g. `on_start: varA = 0`)
            tokens.erase(tokens.begin(), tokens.begin() + 2);
        }

        const bool inStart = (currentSection == Section::OnStart);
        const bool shouldExecute = env.validateOnly
            ? false
            : (inStart ? runStartBlock : runUpdateBlock);

        if (!env.validateOnly && !shouldExecute) {
            continue;
        }

        if (!env.validateOnly && env.destroyedSelf) {
            break;
        }

        LineParser parser(tokens, env, shouldExecute);
        if (!parser.ParseStatementList()) {
            outError = "Line " + std::to_string(lineNo) + ": " + parser.Error();
            return false;
        }
    }

    return true;
}

} // namespace

namespace ScriptEngine {

bool Validate(const std::string& sourceCode, std::string& outError) {
    ExecEnv env;
    env.validateOnly = true;
    return RunScriptSource(sourceCode, env, true, true, outError);
}

void ResetAll(Registry& registry) {
    OriginStorage().clear();

    auto& dense = registry.scripts.Dense();
    for (ScriptComponent& sc : dense) {
        sc.started = false;
        sc.timer = 0.0f;
        sc.varA = 0.0f;
        sc.varB = 0.0f;
        sc.lastError.clear();
    }
}

void UpdateAll(ScriptContext& ctx) {
    if (!ctx.registry) {
        return;
    }

    Registry& reg = *ctx.registry;
    auto& origins = OriginStorage();

    // Snapshot IDs in case scripts mutate entity active state during iteration.
    const std::vector<EntityID> scriptIds = reg.scripts.Ids();

    for (EntityID id : scriptIds) {
        if (!reg.Exists(id) || !reg.ActiveInHierarchy(id) || !reg.scripts.Has(id)) {
            continue;
        }

        ScriptComponent& sc = reg.scripts.Get(id);
        if (!sc.enabled || sc.sourceCode.empty()) {
            continue;
        }

        const bool firstRun = !sc.started;
        if (firstRun) {
            float ox = 0.0f;
            float oy = 0.0f;
            if (reg.transforms.Has(id)) {
                const Transform& t = reg.transforms.Get(id);
                ox = t.x;
                oy = t.y;
            }
            origins[id] = {ox, oy};
        }

        const auto origIt = origins.find(id);
        const float originX = (origIt != origins.end()) ? origIt->second.first : 0.0f;
        const float originY = (origIt != origins.end()) ? origIt->second.second : 0.0f;

        ExecEnv env;
        env.ctx = &ctx;
        env.entity = id;
        env.script = &sc;
        env.originX = originX;
        env.originY = originY;
        env.validateOnly = false;

        std::string errMsg;
        bool ok = true;

        if (firstRun) {
            ok = RunScriptSource(sc.sourceCode, env, true, false, errMsg);
            if (ok) {
                sc.started = true;
            }
        }

        if (ok && !env.destroyedSelf && reg.Exists(id) && reg.ActiveInHierarchy(id)) {
            ok = RunScriptSource(sc.sourceCode, env, false, true, errMsg);
        }

        if (!ok) {
            if (sc.lastError != errMsg) {
                sc.lastError = errMsg;
                Logger::Error("[" + reg.Name(id) + "/" + sc.scriptName + "] " + errMsg, "Script");
            }
        } else {
            sc.lastError.clear();
        }
    }
}

std::vector<std::string> ListScriptFiles(const std::string& dir) {
    std::vector<std::string> files;
    std::error_code ec;
    if (dir.empty() || !fs::exists(dir, ec) || !fs::is_directory(dir, ec)) {
        return files;
    }

    for (const auto& entry : fs::recursive_directory_iterator(dir, ec)) {
        if (ec) {
            break;
        }
        if (!entry.is_regular_file(ec)) {
            continue;
        }
        const std::string ext = ToLowerStr(entry.path().extension().string());
        if (ext == ".ws" || ext == ".waryscript") {
            files.push_back(entry.path().generic_string());
        }
    }

    std::sort(files.begin(), files.end());
    return files;
}

bool SaveScriptFile(const std::string& path, const std::string& sourceCode) {
    if (path.empty()) {
        Logger::Error("ScriptEngine::SaveScriptFile: empty path", "Script");
        return false;
    }

    std::error_code ec;
    const fs::path p(path);
    if (p.has_parent_path()) {
        fs::create_directories(p.parent_path(), ec);
        if (ec) {
            Logger::Error("ScriptEngine::SaveScriptFile: could not create dir for '" + path + "': " + ec.message(), "Script");
            return false;
        }
    }

    std::ofstream out(path, std::ios::binary);
    if (!out.is_open()) {
        Logger::Error("ScriptEngine::SaveScriptFile: could not open '" + path + "' for writing", "Script");
        return false;
    }
    out.write(sourceCode.data(), static_cast<std::streamsize>(sourceCode.size()));
    if (!out.good()) {
        Logger::Error("ScriptEngine::SaveScriptFile: I/O error writing '" + path + "'", "Script");
        return false;
    }

    Logger::Info("Saved script '" + path + "'", "Script");
    return true;
}

bool LoadScriptFile(const std::string& path, std::string& outSourceCode) {
    outSourceCode.clear();
    if (path.empty()) {
        Logger::Error("ScriptEngine::LoadScriptFile: empty path", "Script");
        return false;
    }

    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) {
        Logger::Warn("ScriptEngine::LoadScriptFile: could not open '" + path + "'", "Script");
        return false;
    }

    std::ostringstream oss;
    oss << in.rdbuf();
    outSourceCode = oss.str();
    return true;
}

std::vector<std::pair<std::string, std::string>> GetBuiltInSnippets() {
    return {
        {
            "Spin Continually",
            "// Smoothly rotate entity every frame\n"
            "on_update:\n"
            "rotate(2.2 * dt)\n"
        },
        {
            "Sine Patrol (Horizontal)",
            "// Smooth horizontal patrol around starting position\n"
            "on_start:\n"
            "varA = 0\n"
            "\n"
            "on_update:\n"
            "varA += dt * 1.8\n"
            "x = originX + sin(varA) * 1.5\n"
        },
        {
            "Torch Flicker",
            "// Organic warm torch light & alpha flicker\n"
            "on_update:\n"
            "timer += dt\n"
            "varA = 0.5 + 0.5 * sin(timer * 13.0) * cos(timer * 7.3)\n"
            "light.intensity = 1.45 + varA * 0.45\n"
            "light.radius = 3.1 + varA * 0.35\n"
            "alpha = 0.82 + varA * 0.18\n"
        },
        {
            "WASD Mover",
            "// Top-down WASD movement with Shift speed boost\n"
            "on_start:\n"
            "varA = 3.2\n"
            "\n"
            "on_update:\n"
            "varB = varA\n"
            "if key_down(\"SHIFT\") then varB = varA * 1.6\n"
            "if key_down(\"W\") then move(0, varB * dt)\n"
            "if key_down(\"S\") then move(0, -varB * dt)\n"
            "if key_down(\"A\") then move(-varB * dt, 0)\n"
            "if key_down(\"D\") then move(varB * dt, 0)\n"
        },
        {
            "Pulse Glow & Scale",
            "// Breathing scale & alpha pulse effect\n"
            "on_start:\n"
            "varA = sx\n"
            "varB = sy\n"
            "\n"
            "on_update:\n"
            "timer += dt\n"
            "sx = varA * (1.0 + 0.15 * sin(timer * 3.5))\n"
            "sy = varB * (1.0 + 0.15 * sin(timer * 3.5))\n"
            "alpha = 0.65 + 0.35 * (0.5 + 0.5 * sin(timer * 3.5))\n"
        },
        {
            "Space Burst & Sound",
            "// Press Space to emit particles, play sound, and add score\n"
            "on_update:\n"
            "if key_pressed(\"SPACE\") then spawn_burst(); play_sound(\"coin\"); add_score(10); log(\"Burst triggered!\")\n"
        }
    };
}

} // namespace ScriptEngine
