#pragma once

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <map>
#include <sstream>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace stagelight::util
{

class Json
{
public:
    enum class Type
    {
        Null,
        Bool,
        Number,
        String,
        Array,
        Object
    };

    using Array = std::vector<Json>;
    using Object = std::map<std::string, Json>;

    Json() = default;
    Json(std::nullptr_t) : data_(std::monostate{}) {}
    Json(bool b) : data_(b) {}
    Json(int i) : data_(static_cast<double>(i)) {}
    Json(int64_t i) : data_(static_cast<double>(i)) {}
    Json(uint16_t i) : data_(static_cast<double>(i)) {}
    Json(uint64_t i) : data_(static_cast<double>(i)) {}
    Json(double d) : data_(d) {}
    Json(const char* s) : data_(s ? std::string(s) : std::string()) {}
    Json(std::string s) : data_(std::move(s)) {}
    Json(Array a) : data_(std::move(a)) {}
    Json(Object o) : data_(std::move(o)) {}

    static Json array() { return Json(Array{}); }
    static Json object() { return Json(Object{}); }

    Type type() const noexcept
    {
        switch (data_.index())
        {
            case 0: return Type::Null;
            case 1: return Type::Bool;
            case 2: return Type::Number;
            case 3: return Type::String;
            case 4: return Type::Array;
            case 5: return Type::Object;
            default: return Type::Null;
        }
    }

    bool isNull() const noexcept { return std::holds_alternative<std::monostate>(data_); }
    bool isBool() const noexcept { return std::holds_alternative<bool>(data_); }
    bool isNumber() const noexcept { return std::holds_alternative<double>(data_); }
    bool isString() const noexcept { return std::holds_alternative<std::string>(data_); }
    bool isArray() const noexcept { return std::holds_alternative<Array>(data_); }
    bool isObject() const noexcept { return std::holds_alternative<Object>(data_); }

    bool asBool(bool def = false) const noexcept
    {
        if (const auto* p = std::get_if<bool>(&data_))
            return *p;
        return def;
    }

    double asNumber(double def = 0.0) const noexcept
    {
        if (const auto* p = std::get_if<double>(&data_))
            return *p;
        return def;
    }

    int asInt(int def = 0) const noexcept
    {
        if (const auto* p = std::get_if<double>(&data_))
            return static_cast<int>(std::llround(*p));
        return def;
    }

    const std::string& asString() const noexcept
    {
        static const std::string kEmpty;
        if (const auto* p = std::get_if<std::string>(&data_))
            return *p;
        return kEmpty;
    }

    const Array& asArray() const noexcept
    {
        static const Array kEmpty;
        if (const auto* p = std::get_if<Array>(&data_))
            return *p;
        return kEmpty;
    }

    Array& asArrayMut()
    {
        if (!isArray())
            data_ = Array{};
        return std::get<Array>(data_);
    }

    const Object& asObject() const noexcept
    {
        static const Object kEmpty;
        if (const auto* p = std::get_if<Object>(&data_))
            return *p;
        return kEmpty;
    }

    Object& asObjectMut()
    {
        if (!isObject())
            data_ = Object{};
        return std::get<Object>(data_);
    }

    bool contains(const std::string& key) const noexcept
    {
        const auto* obj = std::get_if<Object>(&data_);
        return obj && obj->find(key) != obj->end();
    }

    const Json& at(const std::string& key) const noexcept
    {
        static const Json kNull;
        const auto* obj = std::get_if<Object>(&data_);
        if (!obj)
            return kNull;
        const auto it = obj->find(key);
        return (it != obj->end()) ? it->second : kNull;
    }

    Json& operator[](const std::string& key)
    {
        return asObjectMut()[key];
    }

    void pushBack(Json value)
    {
        asArrayMut().push_back(std::move(value));
    }

    std::string getString(const std::string& key, const std::string& def = {}) const
    {
        const auto& v = at(key);
        return v.isString() ? v.asString() : def;
    }

    double getNumber(const std::string& key, double def = 0.0) const noexcept
    {
        const auto& v = at(key);
        return v.isNumber() ? v.asNumber(def) : def;
    }

    int getInt(const std::string& key, int def = 0) const noexcept
    {
        const auto& v = at(key);
        return v.isNumber() ? v.asInt(def) : def;
    }

    bool getBool(const std::string& key, bool def = false) const noexcept
    {
        const auto& v = at(key);
        return v.isBool() ? v.asBool(def) : def;
    }

    std::string dump(int indent = -1) const
    {
        std::string out;
        dumpInternal(out, indent, 0);
        return out;
    }

    static bool parse(const std::string& input, Json& out, std::string* errOut = nullptr)
    {
        Parser parser(input);
        if (!parser.parseValue(out))
        {
            if (errOut)
                *errOut = parser.error();
            return false;
        }
        parser.skipWhitespace();
        if (!parser.eof())
        {
            if (errOut)
                *errOut = "Unerwartete Zeichen nach JSON-Ende an Position " + std::to_string(parser.pos());
            return false;
        }
        return true;
    }

    static bool parseFile(const std::string& path, Json& out, std::string* errOut = nullptr)
    {
        std::ifstream ifs(path, std::ios::binary);
        if (!ifs)
        {
            if (errOut)
                *errOut = "Datei konnte nicht geoeffnet werden: " + path;
            return false;
        }
        std::ostringstream ss;
        ss << ifs.rdbuf();
        return parse(ss.str(), out, errOut);
    }

private:
    std::variant<std::monostate, bool, double, std::string, Array, Object> data_;

    static void appendEscapedString(std::string& out, const std::string& s)
    {
        out.push_back('"');
        for (unsigned char c : s)
        {
            switch (c)
            {
                case '"': out += "\\\""; break;
                case '\\': out += "\\\\"; break;
                case '\b': out += "\\b"; break;
                case '\f': out += "\\f"; break;
                case '\n': out += "\\n"; break;
                case '\r': out += "\\r"; break;
                case '\t': out += "\\t"; break;
                default:
                    if (c < 0x20)
                    {
                        char buf[8];
                        std::snprintf(buf, sizeof(buf), "\\u%04X", static_cast<unsigned int>(c));
                        out += buf;
                    }
                    else
                    {
                        out.push_back(static_cast<char>(c));
                    }
                    break;
            }
        }
        out.push_back('"');
    }

    void dumpInternal(std::string& out, int indent, int depth) const
    {
        switch (type())
        {
            case Type::Null:
                out += "null";
                break;
            case Type::Bool:
                out += asBool() ? "true" : "false";
                break;
            case Type::Number:
            {
                const double d = asNumber();
                if (!std::isfinite(d))
                {
                    out += "null";
                    break;
                }
                if (std::floor(d) == d && std::abs(d) < 9007199254740992.0)
                {
                    out += std::to_string(static_cast<int64_t>(d));
                }
                else
                {
                    std::ostringstream oss;
                    oss << std::setprecision(6) << d;
                    out += oss.str();
                }
                break;
            }
            case Type::String:
                appendEscapedString(out, asString());
                break;
            case Type::Array:
            {
                const auto& arr = asArray();
                if (arr.empty())
                {
                    out += "[]";
                    break;
                }
                out.push_back('[');
                for (size_t i = 0; i < arr.size(); ++i)
                {
                    if (i > 0)
                        out.push_back(',');
                    if (indent >= 0)
                    {
                        out.push_back('\n');
                        out.append(static_cast<size_t>((depth + 1) * indent), ' ');
                    }
                    arr[i].dumpInternal(out, indent, depth + 1);
                }
                if (indent >= 0)
                {
                    out.push_back('\n');
                    out.append(static_cast<size_t>(depth * indent), ' ');
                }
                out.push_back(']');
                break;
            }
            case Type::Object:
            {
                const auto& obj = asObject();
                if (obj.empty())
                {
                    out += "{}";
                    break;
                }
                out.push_back('{');
                bool first = true;
                for (const auto& [k, v] : obj)
                {
                    if (!first)
                        out.push_back(',');
                    first = false;
                    if (indent >= 0)
                    {
                        out.push_back('\n');
                        out.append(static_cast<size_t>((depth + 1) * indent), ' ');
                    }
                    appendEscapedString(out, k);
                    out.push_back(':');
                    if (indent >= 0)
                        out.push_back(' ');
                    v.dumpInternal(out, indent, depth + 1);
                }
                if (indent >= 0)
                {
                    out.push_back('\n');
                    out.append(static_cast<size_t>(depth * indent), ' ');
                }
                out.push_back('}');
                break;
            }
        }
    }

    class Parser
    {
    public:
        explicit Parser(const std::string& src) : src_(src) {}

        size_t pos() const noexcept { return pos_; }
        bool eof() const noexcept { return pos_ >= src_.size(); }
        const std::string& error() const noexcept { return err_; }

        void skipWhitespace() noexcept
        {
            while (pos_ < src_.size())
            {
                const char c = src_[pos_];
                if (c == ' ' || c == '\t' || c == '\r' || c == '\n')
                    ++pos_;
                else
                    break;
            }
        }

        bool parseValue(Json& out)
        {
            skipWhitespace();
            if (eof())
                return fail("Unerwartetes Ende der JSON-Eingabe");

            const char c = src_[pos_];
            if (c == '{') return parseObject(out);
            if (c == '[') return parseArray(out);
            if (c == '"')
            {
                std::string s;
                if (!parseString(s))
                    return false;
                out = Json(std::move(s));
                return true;
            }
            if (c == 't') return parseLiteral("true", Json(true), out);
            if (c == 'f') return parseLiteral("false", Json(false), out);
            if (c == 'n') return parseLiteral("null", Json(nullptr), out);
            if (c == '-' || (c >= '0' && c <= '9')) return parseNumber(out);

            return fail(std::string("Unerwartetes Zeichen '") + c + "'");
        }

    private:
        const std::string& src_;
        size_t pos_ { 0 };
        std::string err_;

        bool fail(const std::string& msg)
        {
            err_ = msg + " an Position " + std::to_string(pos_);
            return false;
        }

        bool parseLiteral(const char* lit, Json val, Json& out)
        {
            const size_t len = std::char_traits<char>::length(lit);
            if (src_.compare(pos_, len, lit) == 0)
            {
                pos_ += len;
                out = std::move(val);
                return true;
            }
            return fail(std::string("Ungueltiges Literal, erwartet: ") + lit);
        }

        static void appendUtf8Codepoint(std::string& out, uint32_t cp)
        {
            if (cp <= 0x7F)
            {
                out.push_back(static_cast<char>(cp));
            }
            else if (cp <= 0x7FF)
            {
                out.push_back(static_cast<char>(0xC0 | ((cp >> 6) & 0x1F)));
                out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
            }
            else if (cp <= 0xFFFF)
            {
                out.push_back(static_cast<char>(0xE0 | ((cp >> 12) & 0x0F)));
                out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
                out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
            }
            else
            {
                out.push_back(static_cast<char>(0xF0 | ((cp >> 18) & 0x07)));
                out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
                out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
                out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
            }
        }

        bool parseHex4(uint32_t& code)
        {
            if (pos_ + 4 > src_.size())
                return fail("Unvollstaendige \\uXXXX-Sequenz");
            code = 0;
            for (int i = 0; i < 4; ++i)
            {
                const char c = src_[pos_++];
                code <<= 4;
                if (c >= '0' && c <= '9') code |= static_cast<uint32_t>(c - '0');
                else if (c >= 'a' && c <= 'f') code |= static_cast<uint32_t>(c - 'a' + 10);
                else if (c >= 'A' && c <= 'F') code |= static_cast<uint32_t>(c - 'A' + 10);
                else return fail("Ungueltiges Hex-Zeichen in \\uXXXX");
            }
            return true;
        }

        bool parseString(std::string& out)
        {
            if (eof() || src_[pos_] != '"')
                return fail("Erwartet '\"'");
            ++pos_;
            out.clear();

            while (!eof())
            {
                const char c = src_[pos_++];
                if (c == '"')
                    return true;
                if (c == '\\')
                {
                    if (eof())
                        return fail("Unvollstaendige Escape-Sequenz");
                    const char esc = src_[pos_++];
                    switch (esc)
                    {
                        case '"': out.push_back('"'); break;
                        case '\\': out.push_back('\\'); break;
                        case '/': out.push_back('/'); break;
                        case 'b': out.push_back('\b'); break;
                        case 'f': out.push_back('\f'); break;
                        case 'n': out.push_back('\n'); break;
                        case 'r': out.push_back('\r'); break;
                        case 't': out.push_back('\t'); break;
                        case 'u':
                        {
                            uint32_t cp = 0;
                            if (!parseHex4(cp))
                                return false;
                            if (cp >= 0xD800 && cp <= 0xDBFF && pos_ + 2 <= src_.size() && src_[pos_] == '\\' && src_[pos_ + 1] == 'u')
                            {
                                pos_ += 2;
                                uint32_t low = 0;
                                if (!parseHex4(low))
                                    return false;
                                if (low >= 0xDC00 && low <= 0xDFFF)
                                    cp = 0x10000 + (((cp - 0xD800) << 10) | (low - 0xDC00));
                            }
                            appendUtf8Codepoint(out, cp);
                            break;
                        }
                        default:
                            return fail(std::string("Unbekannte Escape-Sequenz \\") + esc);
                    }
                }
                else
                {
                    out.push_back(c);
                }
            }
            return fail("Nicht geschlossener JSON-String");
        }

        bool parseNumber(Json& out)
        {
            const size_t start = pos_;
            if (src_[pos_] == '-')
                ++pos_;
            if (eof() || !std::isdigit(static_cast<unsigned char>(src_[pos_])))
                return fail("Ungueltige Zahl");
            if (src_[pos_] == '0')
            {
                ++pos_;
            }
            else
            {
                while (!eof() && std::isdigit(static_cast<unsigned char>(src_[pos_])))
                    ++pos_;
            }
            if (!eof() && src_[pos_] == '.')
            {
                ++pos_;
                if (eof() || !std::isdigit(static_cast<unsigned char>(src_[pos_])))
                    return fail("Ungueltige Nachkommastelle");
                while (!eof() && std::isdigit(static_cast<unsigned char>(src_[pos_])))
                    ++pos_;
            }
            if (!eof() && (src_[pos_] == 'e' || src_[pos_] == 'E'))
            {
                ++pos_;
                if (!eof() && (src_[pos_] == '+' || src_[pos_] == '-'))
                    ++pos_;
                if (eof() || !std::isdigit(static_cast<unsigned char>(src_[pos_])))
                    return fail("Ungueltiger Exponent");
                while (!eof() && std::isdigit(static_cast<unsigned char>(src_[pos_])))
                    ++pos_;
            }
            const std::string token = src_.substr(start, pos_ - start);
            try
            {
                size_t idx = 0;
                const double val = std::stod(token, &idx);
                if (idx != token.size())
                    return fail("Zahl nicht vollstaendig geparst");
                out = Json(val);
                return true;
            }
            catch (...)
            {
                return fail("Zahl ausserhalb des gueltigen Bereichs");
            }
        }

        bool parseArray(Json& out)
        {
            ++pos_; // '['
            Array arr;
            skipWhitespace();
            if (!eof() && src_[pos_] == ']')
            {
                ++pos_;
                out = Json(std::move(arr));
                return true;
            }
            while (true)
            {
                Json elem;
                if (!parseValue(elem))
                    return false;
                arr.push_back(std::move(elem));
                skipWhitespace();
                if (eof())
                    return fail("Array nicht geschlossen");
                if (src_[pos_] == ']')
                {
                    ++pos_;
                    out = Json(std::move(arr));
                    return true;
                }
                if (src_[pos_] != ',')
                    return fail("Erwartet ',' oder ']' im Array");
                ++pos_;
            }
        }

        bool parseObject(Json& out)
        {
            ++pos_; // '{'
            Object obj;
            skipWhitespace();
            if (!eof() && src_[pos_] == '}')
            {
                ++pos_;
                out = Json(std::move(obj));
                return true;
            }
            while (true)
            {
                skipWhitespace();
                std::string key;
                if (!parseString(key))
                    return false;
                skipWhitespace();
                if (eof() || src_[pos_] != ':')
                    return fail("Erwartet ':' nach Schluessel");
                ++pos_;
                Json val;
                if (!parseValue(val))
                    return false;
                obj.insert_or_assign(std::move(key), std::move(val));
                skipWhitespace();
                if (eof())
                    return fail("Objekt nicht geschlossen");
                if (src_[pos_] == '}')
                {
                    ++pos_;
                    out = Json(std::move(obj));
                    return true;
                }
                if (src_[pos_] != ',')
                    return fail("Erwartet ',' oder '}' im Objekt");
                ++pos_;
            }
        }
    };
};

} // namespace stagelight::util
