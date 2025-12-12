#include "http_router.hpp"
#include "core/logging.hpp"
#include <sstream>

void HttpRouter::addRoute(http::verb method, const std::string& path_pattern, 
                         std::shared_ptr<RequestHandler> handler) {
    std::vector<std::string> param_names;
    std::string regex_pattern = patternToRegex(path_pattern, param_names);
    
    routes_.emplace_back(method, regex_pattern, param_names, handler);
    
    LOG_INFO("Added route: ", http::to_string(method), " ", path_pattern);
}

HttpResponse HttpRouter::route(const http::request<http::string_body>& req) {
    std::string target = std::string(req.target());

    // Handle CORS preflight requests
    if (req.method() == http::verb::options) {
        http::response<http::string_body> res{http::status::ok, req.version()};
        addCorsHeaders(res);
        res.set(http::field::content_length, "0");
        res.prepare_payload();
        return res;
    }

    // Try to match route
    for (const auto& route : routes_) {
        if (route.method != req.method()) {
            continue;
        }

        std::smatch matches;
        if (std::regex_match(target, matches, route.path_pattern)) {
            // Extract path parameters
            std::map<std::string, std::string> path_params;
            for (size_t i = 1; i < matches.size() && i - 1 < route.param_names.size(); ++i) {
                path_params[route.param_names[i - 1]] = matches[i].str();
            }

            // Additional null check for handler before calling
            if (!route.handler) {
                LOG_ERROR("Handler is null for route: ", http::to_string(route.method), " ", target);
                return createErrorResponse(http::status::internal_server_error,
                                         "Handler not available");
            }

            try {
                auto response = route.handler->handle(req, path_params);

                // Add CORS headers to variant response using std::visit
                std::visit([this](auto& res) {
                    this->addCorsHeaders(res);
                }, response);

                return response;
            } catch (const std::exception& e) {
                LOG_ERROR("Handler error for ", target, ": ", e.what());
                return createErrorResponse(http::status::internal_server_error, 
                                         "Internal server error");
            }
        }
    }
    
    // No route found
    LOG_INFO("No route found for: ", http::to_string(req.method()), " ", target);
    return createErrorResponse(http::status::not_found, "Endpoint not found");
}

std::string HttpRouter::patternToRegex(const std::string& pattern, 
                                      std::vector<std::string>& param_names) {
    std::string regex_pattern = pattern;
    std::regex param_regex(R"(\{([^}]+)\})");
    std::sregex_iterator iter(pattern.begin(), pattern.end(), param_regex);
    std::sregex_iterator end;
    
    param_names.clear();
    
    // Replace {param} with ([^/]+) and collect parameter names
    for (auto it = iter; it != end; ++it) {
        param_names.push_back(it->str(1));
    }
    
    regex_pattern = std::regex_replace(regex_pattern, param_regex, "([^/]+)");
    
    // Escape special regex characters except our parameter placeholders
    std::regex special_chars(R"([\.\+\*\?\[\^\]\$\(\)\|\{\}\\])");
    regex_pattern = std::regex_replace(regex_pattern, special_chars, R"(\$&)");
    
    // Restore our parameter patterns (note: / is not escaped in special_chars)
    regex_pattern = std::regex_replace(regex_pattern, std::regex(R"(\\\(\\\[\\\^/\\\]\\\+\\\))"), "([^/]+)");
    
    return "^" + regex_pattern + "$";
}

http::response<http::string_body> HttpRouter::createErrorResponse(
    http::status status, const std::string& message) {
    
    http::response<http::string_body> res{status, 11};
    res.set(http::field::content_type, "application/json");
    
    std::ostringstream json;
    json << "{"
         << "\"success\": false,"
         << "\"error\": \"" << message << "\""
         << "}";
    
    res.body() = json.str();
    res.prepare_payload();
    addCorsHeaders(res);
    
    return res;
}

void HttpRouter::addCorsHeaders(http::response<http::string_body>& res) {
    res.set(http::field::access_control_allow_origin, "*");
    res.set(http::field::access_control_allow_methods, "GET, POST, PUT, DELETE, OPTIONS");
    res.set(http::field::access_control_allow_headers, "Content-Type, Authorization");
    res.set(http::field::access_control_max_age, "86400");
}

void HttpRouter::addCorsHeaders(http::response<http::file_body>& res) {
    res.set(http::field::access_control_allow_origin, "*");
    res.set(http::field::access_control_allow_methods, "GET, POST, PUT, DELETE, OPTIONS");
    res.set(http::field::access_control_allow_headers, "Content-Type, Authorization");
    res.set(http::field::access_control_max_age, "86400");
}
