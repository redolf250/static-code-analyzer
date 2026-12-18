#include "analysis/file_cache.hpp"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <stdexcept>

#include <nlohmann/json.hpp>

#include "scars/core/path_utils.hpp"

namespace fs = std::filesystem;

namespace scars::analysis {
namespace {

using Json = nlohmann::json;

std::string hex(std::uint64_t value) {
    char text[17];
    std::snprintf(text, sizeof text, "%016llx", static_cast<unsigned long long>(value));
    return text;
}

// ---- Writing ----

Json to_json(const parse::Location& location) { return Json::array({location.line, location.column}); }

Json to_json(const parse::Range& range) {
    return Json::array({range.begin.line, range.begin.column, range.end.line, range.end.column});
}

Json to_json(const Finding& finding) {
    return {{"rule", finding.rule},
            {"file", finding.file},
            {"at", to_json(finding.location)},
            {"severity", static_cast<int>(finding.severity)},
            {"confidence", static_cast<int>(finding.confidence)},
            {"description", finding.description},
            {"suggestion", finding.suggestion}};
}

Json to_json(const graph::CallNode& node) {
    return {{"file", node.file}, {"name", node.name}, {"at", to_json(node.location)}};
}

Json to_json(const graph::Import& import) {
    return {{"module", import.module}, {"name", import.name}};
}

Json to_json(const graph::FileSummary& summary) {
    Json document;
    document["functions"] = Json::array();
    for (const auto& function : summary.functions) document["functions"].push_back(to_json(function));

    document["calls"] = Json::array();
    for (const graph::CallSite& call : summary.calls) {
        document["calls"].push_back({static_cast<int>(call.kind), call.caller, call.target,
                                     call.member, call.reason, call.potential});
    }
    document["symbol_functions"] = Json::array();
    for (const auto& [symbol, function] : summary.symbol_functions) {
        document["symbol_functions"].push_back({symbol, function});
    }
    document["classes"] = Json::array();
    for (const auto& [symbol, info] : summary.classes) {
        Json statics = Json::array();
        for (const auto& [name, function] : info.statics) statics.push_back({name, function});
        document["classes"].push_back(
            {symbol, info.constructor ? Json(*info.constructor) : Json(nullptr), statics});
    }
    document["imports"] = Json::array();
    for (const auto& [symbol, import] : summary.imports) {
        document["imports"].push_back({symbol, to_json(import)});
    }
    document["exports"] = Json::array();
    for (const auto& [name, entry] : summary.exports) {
        document["exports"].push_back(
            {name, entry.symbol ? Json(*entry.symbol) : Json(nullptr),
             entry.function ? Json(*entry.function) : Json(nullptr),
             entry.from ? to_json(*entry.from) : Json(nullptr)});
    }
    document["star_exports"] = summary.star_exports;
    document["reassigned"] = Json::array();
    for (const bool value : summary.reassigned) document["reassigned"].push_back(value);
    document["dynamic_imports"] = Json::array();
    for (const graph::DynamicImport& import : summary.dynamic_imports) {
        document["dynamic_imports"].push_back({import.file, to_json(import.location)});
    }
    return document;
}

// ---- Reading. `at` throws on a missing key and `get` on a wrong type; the caller
// treats any exception as a damaged entry. ----

parse::Location location_from(const Json& value) {
    return {value.at(0).get<std::uint32_t>(), value.at(1).get<std::uint32_t>()};
}

parse::Range range_from(const Json& value) {
    return {{value.at(0).get<std::uint32_t>(), value.at(1).get<std::uint32_t>()},
            {value.at(2).get<std::uint32_t>(), value.at(3).get<std::uint32_t>()}};
}

Severity severity_from(int value) {
    if (value < 0 || value > static_cast<int>(Severity::Critical)) {
        throw std::runtime_error("bad severity");
    }
    return static_cast<Severity>(value);
}

Finding finding_from(const Json& value) {
    const int confidence = value.at("confidence").get<int>();
    if (confidence < 0 || confidence > 1) throw std::runtime_error("bad confidence");
    Finding finding(value.at("rule").get<std::string>(), value.at("file").get<std::string>(),
                    location_from(value.at("at")), severity_from(value.at("severity").get<int>()),
                    static_cast<Confidence>(confidence), value.at("description").get<std::string>(),
                    value.at("suggestion").get<std::string>());
    return finding;
}

graph::CallNode node_from(const Json& value) {
    return {value.at("file").get<std::string>(), value.at("name").get<std::string>(),
            location_from(value.at("at"))};
}

graph::Import import_from(const Json& value) {
    return {value.at("module").get<std::string>(), value.at("name").get<std::string>()};
}

std::optional<std::size_t> optional_index(const Json& value) {
    if (value.is_null()) return std::nullopt;
    return value.get<std::size_t>();
}

graph::FileSummary summary_from(const Json& document) {
    graph::FileSummary summary;
    for (const Json& function : document.at("functions")) summary.functions.push_back(node_from(function));
    for (const Json& call : document.at("calls")) {
        const int kind = call.at(0).get<int>();
        if (kind < 0 || kind > static_cast<int>(graph::CallSite::Kind::Unresolved)) {
            throw std::runtime_error("bad call kind");
        }
        summary.calls.push_back({static_cast<graph::CallSite::Kind>(kind),
                                 call.at(1).get<std::size_t>(), call.at(2).get<std::size_t>(),
                                 call.at(3).get<std::string>(), call.at(4).get<std::string>(),
                                 call.at(5).get<bool>()});
    }
    for (const Json& pair : document.at("symbol_functions")) {
        summary.symbol_functions.emplace(pair.at(0).get<std::size_t>(), pair.at(1).get<std::size_t>());
    }
    for (const Json& entry : document.at("classes")) {
        graph::ClassInfo info;
        info.constructor = optional_index(entry.at(1));
        for (const Json& method : entry.at(2)) {
            info.statics.emplace(method.at(0).get<std::string>(), method.at(1).get<std::size_t>());
        }
        summary.classes.emplace(entry.at(0).get<std::size_t>(), std::move(info));
    }
    for (const Json& entry : document.at("imports")) {
        summary.imports.emplace(entry.at(0).get<std::size_t>(), import_from(entry.at(1)));
    }
    for (const Json& entry : document.at("exports")) {
        graph::Export exported;
        exported.symbol = optional_index(entry.at(1));
        exported.function = optional_index(entry.at(2));
        if (!entry.at(3).is_null()) exported.from = import_from(entry.at(3));
        summary.exports.emplace(entry.at(0).get<std::string>(), std::move(exported));
    }
    summary.star_exports = document.at("star_exports").get<std::vector<std::string>>();
    for (const Json& value : document.at("reassigned")) summary.reassigned.push_back(value.get<bool>());
    for (const Json& entry : document.at("dynamic_imports")) {
        summary.dynamic_imports.push_back({entry.at(0).get<std::string>(), location_from(entry.at(1))});
    }
    return summary;
}

}  // namespace

std::uint64_t content_hash(std::string_view bytes) {
    std::uint64_t hash = 14695981039346656037ULL;
    for (const char byte : bytes) {
        hash ^= static_cast<unsigned char>(byte);
        hash *= 1099511628211ULL;
    }
    return hash;
}

FileCache::FileCache(fs::path directory) : directory_(std::move(directory)) {
    std::error_code error;
    fs::create_directories(directory_, error);
    if (error || !fs::is_directory(directory_, error)) {
        throw std::runtime_error("cannot use the cache folder: " + to_utf8(directory_));
    }
}

fs::path FileCache::entry_path(const std::string& path) const {
    return directory_ / (hex(content_hash(path)) + ".json");
}

bool FileCache::load(const std::string& path, std::uint64_t hash, FileResult& result,
                     std::optional<graph::FileSummary>& summary) {
    const fs::path file = entry_path(path);
    std::error_code error;
    if (!fs::is_regular_file(file, error)) {
        ++statistics_.misses;
        return false;
    }
    try {
        std::ifstream stream(file, std::ios::binary);
        const std::string text((std::istreambuf_iterator<char>(stream)),
                               std::istreambuf_iterator<char>());
        const Json document = Json::parse(text);

        // An entry for another file, content or version is simply not ours.
        if (document.at("format").get<int>() != format ||
            document.at("tool").get<std::string>() != SCARS_VERSION ||
            document.at("path").get<std::string>() != path ||
            document.at("hash").get<std::string>() != hex(hash)) {
            ++statistics_.misses;
            return false;
        }

        FileResult loaded;
        loaded.path = path;
        const Json& body = document.at("result");
        for (const Json& e : body.at("errors")) {
            loaded.parsed.errors.push_back({location_from(e.at(0)), e.at(1).get<std::string>()});
        }
        loaded.parsed.functions = body.at("functions").get<std::size_t>();
        loaded.parsed.classes = body.at("classes").get<std::size_t>();
        const Json& counts = body.at("constructs");
        parse::ConstructCounts& c = loaded.parsed.constructs;
        std::size_t* const fields[] = {
            &c.variable_declarations, &c.function_declarations, &c.function_expressions,
            &c.arrow_functions,       &c.methods,               &c.class_declarations,
            &c.class_expressions,     &c.conditional_statements, &c.conditional_expressions,
            &c.loops,                 &c.return_statements,     &c.function_calls,
            &c.expression_statements, &c.assignments};
        if (counts.size() != std::size(fields)) throw std::runtime_error("bad construct counts");
        for (std::size_t i = 0; i < std::size(fields); ++i) *fields[i] = counts.at(i).get<std::size_t>();

        for (const Json& f : body.at("function_metrics")) {
            metrics::FunctionMetric metric;
            metric.name = f.at(0).get<std::string>();
            metric.location = location_from(f.at(1));
            metric.complexity = f.at(2).get<std::size_t>();
            metric.end = location_from(f.at(3));
            loaded.functions.push_back(std::move(metric));
        }
        for (const Json& l : body.at("loops")) loaded.loops.push_back(range_from(l));
        for (const Json& f : body.at("findings")) loaded.findings.push_back(finding_from(f));
        loaded.cfg_nodes = body.at("cfg_nodes").get<std::size_t>();
        loaded.cfg_edges = body.at("cfg_edges").get<std::size_t>();
        loaded.rules_applied = body.at("rules_applied").get<bool>();

        std::optional<graph::FileSummary> loaded_summary;
        if (!body.at("summary").is_null()) loaded_summary = summary_from(body.at("summary"));

        result = std::move(loaded);
        summary = std::move(loaded_summary);
        ++statistics_.hits;
        return true;
    } catch (const std::exception&) {
        ++statistics_.damaged;
        ++statistics_.misses;
        return false;
    }
}

void FileCache::store(const std::string& path, std::uint64_t hash, const FileResult& result,
                      const std::optional<graph::FileSummary>& summary) {
    Json errors = Json::array();
    for (const parse::SyntaxError& error : result.parsed.errors) {
        errors.push_back({to_json(error.location), error.message});
    }
    const parse::ConstructCounts& c = result.parsed.constructs;
    Json function_metrics = Json::array();
    for (const metrics::FunctionMetric& metric : result.functions) {
        function_metrics.push_back(
            {metric.name, to_json(metric.location), metric.complexity, to_json(metric.end)});
    }
    Json loops = Json::array();
    for (const parse::Range& loop : result.loops) loops.push_back(to_json(loop));
    Json findings = Json::array();
    for (const Finding& finding : result.findings) findings.push_back(to_json(finding));

    const Json document = {
        {"format", format},
        {"tool", SCARS_VERSION},
        {"path", path},
        {"hash", hex(hash)},
        {"result",
         {{"errors", errors},
          {"functions", result.parsed.functions},
          {"classes", result.parsed.classes},
          {"constructs",
           {c.variable_declarations, c.function_declarations, c.function_expressions,
            c.arrow_functions, c.methods, c.class_declarations, c.class_expressions,
            c.conditional_statements, c.conditional_expressions, c.loops, c.return_statements,
            c.function_calls, c.expression_statements, c.assignments}},
          {"function_metrics", function_metrics},
          {"loops", loops},
          {"findings", findings},
          {"cfg_nodes", result.cfg_nodes},
          {"cfg_edges", result.cfg_edges},
          {"rules_applied", result.rules_applied},
          {"summary", summary ? to_json(*summary) : Json(nullptr)}}}};

    // Write beside the entry and rename, so that an interrupted run never leaves half
    // an entry under the real name.
    const fs::path file = entry_path(path);
    fs::path temporary = file;
    temporary += ".tmp";
    std::error_code error;
    {
        std::ofstream stream(temporary, std::ios::binary | std::ios::trunc);
        stream << document.dump(-1, ' ', false, Json::error_handler_t::replace);
        stream.flush();
        if (!stream) {
            fs::remove(temporary, error);
            ++statistics_.write_failures;
            return;
        }
    }
    fs::rename(temporary, file, error);
    if (error) {  // Some systems will not rename over an existing file.
        fs::remove(file, error);
        fs::rename(temporary, file, error);
    }
    if (error) {
        fs::remove(temporary, error);
        ++statistics_.write_failures;
        return;
    }
    ++statistics_.stored;
}

}  // namespace scars::analysis
