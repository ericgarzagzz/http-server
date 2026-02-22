# Simple HTTP Server

**Purpose** Build a very straightforward http server in order to understand better how http really works under the hood. This is also because I want to learn a bit of C in the process, so it's very likely there's going to be a lot of bad code and weird patterns

**Phase 1: Serve static HTML page**

Build enough so that a static HTML content can be served through `GET /`. No multi-threads, nothing fancy

- [X] Create a server that can listen to HTTP requests and dumps the raw request into stdout
- [X] Read method, path, and HTTP version from request
- [ ] Send a hard coded response with a `200 OK` status and mock HTML
- [ ] Read and parse headers from request
- [ ] Minimal router: `GET /` returns HTML, `POST /echo` parses the request and sends back the body as the response. Any other route should come back as `404 Not Found`
- [ ] Keep the server running and processing requests

**Phase 2: Coming soon**
