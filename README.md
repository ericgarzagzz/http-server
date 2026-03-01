# Simple HTTP Server

**Purpose** Build a very straightforward http server in order to understand better how http really works under the hood. This is also because I want to learn a bit of C in the process, so it's very likely there's going to be a lot of bad code and weird patterns

**Phase 1: Serve static HTML page**

Build enough so that a static HTML content can be served through `GET /`. No multi-threads, nothing fancy

- [X] Create a server that can listen to HTTP requests and dumps the raw request into stdout
- [X] Read method, path, and HTTP version from request
- [X] Send a hard coded response with a `200 OK` status and mock HTML
- [X] Read and parse headers from request
- [X] Minimal router: `GET /` returns HTML, `POST /echo` parses the request and sends back the body as the response. Any other route should come back as `404 Not Found`
- [X] Keep the server running and processing requests

**Phase 2: Make it technically correct**

Improve correctness without turning this into a production server.

- [X] Detect end of headers using `\r\n\r\n` instead of naive splitting
- [X] Parse request only after full headers are received
- [X] Read body strictly based on `Content-Length`
- [X] Support request bodies larger than the initial buffer (multiple `read()` calls)
- [X] Add `Content-Length` header to all responses
- [X] Return `400 Bad Request` for malformed request lines
- [X] Return `405 Method Not Allowed` for unsupported methods
- [X] Run with sanitizers (ASan/LSan) and fix memory issues
- [X] Stop unnecessary `strdup` calls and parse request in-place when possible

**Phase 3: Serve real static files**

Serve files inside a `www/` directory.

- [ ] Serve files from a `www/` directory (e.g. `GET /index.html` -> `./www/index.html`)
- [ ] Default route: `GET /` serves `./www/index.html`
- [ ] Return `404 Not Found` when file does not exist
- [ ] Add minimal `Content-Type` support by extension (`.html`, `.css`, `.js`, `.png`, `.jpg`, `.ico`, fallback `application/octet-stream`)
- [ ] Prevent path traversal
- [ ] Stream file contents to the socket (do not load entire file into memory)

---
