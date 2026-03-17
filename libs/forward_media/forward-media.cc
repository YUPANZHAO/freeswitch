#include "forward-media.h"

#include <iostream>

namespace forward_media
{

void forward_media_config_set(const config& cfg) {
    FORWARD_MEDIA_CONFIG = cfg;
}

static int next_port() {
    static int port = FORWARD_MEDIA_CONFIG.port_base;
    int ret_port = port;
    port += 2;
    if(port > FORWARD_MEDIA_CONFIG.port_base + FORWARD_MEDIA_CONFIG.port_num)
        port = FORWARD_MEDIA_CONFIG.port_base;
    return ret_port;
}

stream::stream(session* sess): sess(sess), type(UNKNOW) {
    main.local_port = rtcp.local_port = 0;
    main.handle = rtcp.handle = NULL;
    main.remote_addr = rtcp.remote_addr = NULL;
}

stream::~stream() {
    if(main.handle) uv_close((uv_handle_t*) main.handle, uv_handle_close_cb);
    if(rtcp.handle) uv_close((uv_handle_t*) rtcp.handle, uv_handle_close_cb);
}

int stream::set_remote_addr(const char* host, int main_port, int rtcp_port) {
    int is_ipv6 = strchr(host, ':') ? 1 : 0;

    int r = trans_set_remote_addr(&main, host, main_port, is_ipv6);
    if(r) return r;
    if(rtcp_port) {
        r = trans_set_remote_addr(&rtcp, host, rtcp_port, is_ipv6);
        if(r) return r;
    }

    return 0;
}

int stream::alloc(bool is_ipv6, bool enable_rtcp) {
    int r;

    int port_begin = next_port();
    int port_cur = port_begin;
    do {
        if(!(r = trans_alloc(&main, port_cur, is_ipv6))
        && (!enable_rtcp || !(r = trans_alloc(&rtcp, port_cur + 1, is_ipv6)))) {
            main.local_port = port_cur;
            if(enable_rtcp) rtcp.local_port = port_cur + 1;
            break;
        }

        port_cur = next_port();
        if(port_cur == port_begin) {
            return -1;
        }
    }while(1);

    return r;
}

int stream::sendto_main_stream(const char* buf, ssize_t len) {
    return trans_send(&main, buf, len);
}

int stream::sendto_rtcp_stream(const char* buf, ssize_t len) {
    return trans_send(&rtcp, buf, len);
}

int stream::trans_set_remote_addr(trans* t, const char* host, int port, bool is_ipv6) {
    int r = 0;
    if(is_ipv6) {
        r = uv_ip6_addr(host, port, &t->remote_ip6_addr);
        t->remote_addr = (sockaddr*) &t->remote_ip6_addr;
    } else {
        r = uv_ip4_addr(host, port, &t->remote_ip4_addr);
        t->remote_addr = (sockaddr*) &t->remote_ip4_addr;
    }
    return r;
}

int stream::trans_alloc(trans* t, int listen_port, bool is_ipv6) {
    if(t->handle) uv_close((uv_handle_t*) t->handle, uv_handle_close_cb);

    t->handle = (uv_udp_t*) malloc(sizeof(uv_udp_t));
    int r = uv_udp_init(&sess->loop()->loop, t->handle);
    if(r) {
        free(t->handle);
        t->handle = NULL;
        return r;
    }

    uv_handle_set_data((uv_handle_t*) t->handle, this);

    struct sockaddr* addr;
    struct sockaddr_in6 addr6;
    struct sockaddr_in addr4;
    if(is_ipv6) {
        uv_ip6_addr("::1", listen_port, &addr6);
        addr = (sockaddr*) &addr6;
    }else {
        uv_ip4_addr("0.0.0.0", listen_port, &addr4);   
        addr = (sockaddr*) &addr4;
    }

    r = uv_udp_bind(t->handle, (const struct sockaddr*) addr, 0);
    if(r) return r;

    return uv_udp_recv_start(t->handle, uv_handle_alloc_cb, uv_handle_recv_cb);
}

int stream::trans_send(trans* t, const char* buf, ssize_t len) {
    if(t->handle == NULL || t->remote_addr == NULL) return -1;

    uv_udp_send_t* req;
    req = (uv_udp_send_t*) malloc(sizeof *req);
    char* data = (char*) malloc(len);
    memcpy(data, buf, len);
    uv_buf_t sndbuf = uv_buf_init(data, len);
    req->data = data;

    uv_udp_send(req, t->handle, &sndbuf, 1, (const sockaddr*) t->remote_addr, uv_handle_send_cb);
}

void stream::uv_handle_close_cb(uv_handle_t* handle) {
    if(!handle) return;
    free((uv_udp_t*) handle);
    /* this stream maybe delete, don't use any member */
}

void stream::uv_handle_alloc_cb(uv_handle_t* handle,
                     size_t suggested_size,
                     uv_buf_t* buf) {
    assert(suggested_size <= EVENT_LOOP_SLAB_BUF_SIZE);
    stream* s = (stream*) uv_handle_get_data(handle);
    buf->base = s->sess->loop()->slab;
    buf->len = EVENT_LOOP_SLAB_BUF_SIZE;
}

void stream::uv_handle_recv_cb(uv_udp_t* handle,
                       ssize_t nread,
                       const uv_buf_t* rcvbuf,
                       const struct sockaddr* addr,
                       unsigned flags) {
    if(nread <= 0) return;

    stream* s = (stream*) uv_handle_get_data((uv_handle_t*) handle);
    int is_rtcp = (s->rtcp.handle && s->rtcp.handle == handle) ? 1 : 0;
    session* peer = s->sess->peer_session();
    if(peer) {
        peer->send(s->type, rcvbuf->base, nread, is_rtcp);
    }else {
        int dumpme = 1;
    }

    sockaddr* cur_addr = is_rtcp ? s->rtcp.remote_addr : s->main.remote_addr;
    if(addr && cur_addr) {
        if(addr->sa_family != cur_addr->sa_family) return;
        if(addr->sa_family == AF_INET) {
            const struct sockaddr_in* addr4 = (const struct sockaddr_in*) addr;
            struct sockaddr_in* cur_addr4 = (struct sockaddr_in*) cur_addr;
            
            if(addr4->sin_addr.s_addr != cur_addr4->sin_addr.s_addr
            || addr4->sin_port != cur_addr4->sin_port) {
                cur_addr4->sin_addr.s_addr = addr4->sin_addr.s_addr;
                cur_addr4->sin_port = addr4->sin_port;
            }
        }else if(addr->sa_family == AF_INET6) {
            const struct sockaddr_in6* addr6 = (const struct sockaddr_in6*) addr;
            struct sockaddr_in6* cur_addr6 = (struct sockaddr_in6*) cur_addr;
            
            if(memcmp(&addr6->sin6_addr, &cur_addr6->sin6_addr, sizeof(struct in6_addr)) != 0
            || addr6->sin6_port != cur_addr6->sin6_port) {
                memcpy(&cur_addr6->sin6_addr, &addr6->sin6_addr, sizeof(struct in6_addr));
                cur_addr6->sin6_port = addr6->sin6_port;
            }
        }
    }
}

void stream::uv_handle_send_cb(uv_udp_send_t* req, int status) {
    if(req->data) free((char*) req->data);
    free(req);
}

session::session(event_loop* el): el(el), peer_session_p(NULL) {
    for(size_t i=0; i < STREAM_M_TYPE_COUNT; ++i) {
        streams[i] = NULL;
    }
}

session::~session() {
    el->invoke([this]() {
        if(peer_session()) {
            peer_session()->set_peer_session(NULL);
            set_peer_session(NULL);
        }
        for(size_t i=0; i < STREAM_M_TYPE_COUNT; ++i) {
            if(!streams[i]) continue;
            delete streams[i];
            streams[i] = NULL;
        }
    });
}

stream* session::build_stream(stream_m_type type) {
    assert(type != UNKNOW);
    if(streams[type]) return NULL;
    stream* s = new stream(this);
    streams[type] = s;
    s->set_type(type);
    return s;
}

void session::send(stream_m_type type, const char* buf, ssize_t len, int is_rtcp) {
    if(type == UNKNOW) return;
    stream* s = streams[type];
    if(!s) return;

    if(is_rtcp) {
        s->sendto_rtcp_stream(buf, len);
    }else {
        s->sendto_main_stream(buf, len);
    }
}

event_loop::event_loop() : run_thread(nullptr) {
    uv_loop_init(&loop);

    uv_async_init(&loop, &async_handle, async_cb);
    uv_handle_set_data((uv_handle_t*) &async_handle, this);
    
    uv_async_init(&loop, &exit_handle, exit_cb);
    uv_handle_set_data((uv_handle_t*) &exit_handle, this);
    
    run();
}

event_loop::event_loop(const config & cfg) : event_loop() {
    forward_media_config_set(cfg);
}

event_loop::~event_loop() {
    stop();
    uv_loop_close(&loop);
}

void event_loop::run() {
    if(run_thread) return;
    run_thread = std::make_shared<std::thread>([this]() {
        uv_run(&loop, UV_RUN_DEFAULT);
    });
}

void event_loop::stop() {
    {
        std::lock_guard<std::mutex> lk(mutex);
        uv_async_send(&exit_handle);
    }
    if(run_thread && run_thread->joinable())
        run_thread->join();
}

void event_loop::invoke(std::function<void()> oper) {
    std::lock_guard<std::mutex> lk(mutex);

    std::unique_lock<std::mutex> lock(async_mutex);
    async_oper = oper;
    uv_async_send(&async_handle);
    async_oper_finish.wait_for(lock, std::chrono::seconds(5));
}

void event_loop::async_cb(uv_async_t* handle) {
    event_loop* el = (event_loop*) uv_handle_get_data((uv_handle_t*) handle);
    {
        std::unique_lock<std::mutex> lock(el->async_mutex);
        el->async_oper();
    }
    el->async_oper_finish.notify_one();
}

void event_loop::exit_cb(uv_async_t* handle) {
    event_loop* el = (event_loop*) uv_handle_get_data((uv_handle_t*) handle);
    uv_stop(&el->loop);
}

}