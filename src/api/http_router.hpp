#ifndef HTTP_ROUTER_HPP
#define HTTP_ROUTER_HPP

#include <boost/beast/http.hpp>
#include <functional>
#include <map>
#include <string>
#include <regex>
#include <memory>
#include <variant>

namespace http = boost::beast::http;

/**
 * @brief Variant type for different HTTP response body types
 *
 * Supports both string_body (for JSON/text) and file_body (for efficient file streaming)
 */
using HttpResponse = std::variant<
    http::response<http::string_body>,
    http::response<http::file_body>
>;

/**
 * @brief HTTP request handler interface
 */
class RequestHandler {
public:
    virtual ~RequestHandler() = default;

    /**
     * @brief Handle HTTP request
     * @param req HTTP request
     * @param path_params Extracted path parameters
     * @return HTTP response (can be string_body or file_body)
     */
    virtual HttpResponse handle(
        const http::request<http::string_body>& req,
        const std::map<std::string, std::string>& path_params
    ) = 0;
};

/**
 * @brief Route definition
 */
struct Route {
    http::verb method;
    std::regex path_pattern;
    std::vector<std::string> param_names;
    std::shared_ptr<RequestHandler> handler;
    
    Route(http::verb m, const std::string& pattern, 
          const std::vector<std::string>& params,
          std::shared_ptr<RequestHandler> h)
        : method(m), path_pattern(pattern), param_names(params), handler(h) {}
};

/**
 * @brief HTTP Router for REST API endpoints
 * 
 * Provides routing functionality for HTTP requests with support for
 * path parameters, different HTTP methods, and modular request handlers.
 */
class HttpRouter {
public:
    /**
     * @brief Constructor
     */
    HttpRouter() = default;

    /**
     * @brief Add route with path parameters
     * @param method HTTP method
     * @param path_pattern Path pattern with parameters (e.g., "/api/recordings/{id}")
     * @param handler Request handler
     */
    void addRoute(http::verb method, const std::string& path_pattern, 
                  std::shared_ptr<RequestHandler> handler);

    /**
     * @brief Route HTTP request to appropriate handler
     * @param req HTTP request
     * @return HTTP response (variant type supporting both string_body and file_body)
     */
    HttpResponse route(const http::request<http::string_body>& req);

private:
    std::vector<Route> routes_;

    /**
     * @brief Convert path pattern to regex and extract parameter names
     * @param pattern Path pattern (e.g., "/api/recordings/{id}")
     * @param param_names Output parameter names
     * @return Regex pattern
     */
    std::string patternToRegex(const std::string& pattern,
                              std::vector<std::string>& param_names);

    /**
     * @brief Create error response
     * @param status HTTP status code
     * @param message Error message
     * @return HTTP response
     */
    http::response<http::string_body> createErrorResponse(
        http::status status, const std::string& message);

    /**
     * @brief Add CORS headers to string_body response
     * @param res HTTP response
     */
    void addCorsHeaders(http::response<http::string_body>& res);

    /**
     * @brief Add CORS headers to file_body response
     * @param res HTTP response
     */
    void addCorsHeaders(http::response<http::file_body>& res);
};

#endif // HTTP_ROUTER_HPP
