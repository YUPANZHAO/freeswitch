#ifndef FORWARD_MEDIA_H
#define FORWARD_MEDIA_H

#include "uv.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <mutex>
#include <functional>
#include <condition_variable>
#include <thread>
#include <memory>

namespace forward_media
{

#define EVENT_LOOP_SLAB_BUF_SIZE 65536
#define FORWARD_MEDIA_PORT_BASE_DEFAULT 20000
#define FORWARD_MEDIA_PORT_NUM_DEFAULT  20000

static struct config
{
    int port_base   = FORWARD_MEDIA_PORT_BASE_DEFAULT;
    int port_num    = FORWARD_MEDIA_PORT_NUM_DEFAULT;
} FORWARD_MEDIA_CONFIG;

void forward_media_config_set(const config& cfg);

enum stream_m_type 
{
    UNKNOW,
    AUDIO,
    MAIN_VIDEO,
    SLIDES_VIDEO,
    BFCP,
    H224,
    WEBRTC,

    /* add new type before this line */
    STREAM_M_TYPE_COUNT,
};

class session;
class event_loop;

class stream {    
    struct trans
    {
        int local_port;
        uv_udp_t* handle;

        sockaddr* remote_addr;
        struct sockaddr_in remote_ip4_addr;
        struct sockaddr_in6 remote_ip6_addr;
    };

public:
    stream(session* sess);
    ~stream();

    void set_type(stream_m_type t) { type = t; }

    int set_remote_addr(const char* host, int main_port, int rtcp_port);
    int alloc(bool is_ipv6, bool enable_rtcp);

    int local_main_port() { return main.local_port; }
    int local_rtcp_port() { return rtcp.local_port; }

    int sendto_main_stream(const char* buf, ssize_t len);
    int sendto_rtcp_stream(const char* buf, ssize_t len);

private:
    int trans_set_remote_addr(trans* t, const char* host, int port, bool is_ipv6);
    int trans_alloc(trans* t, int listen_port, bool is_ipv6);
    int trans_send(trans* t, const char* buf, ssize_t len);

    static void uv_handle_close_cb(uv_handle_t* handle);
    static void uv_handle_alloc_cb(uv_handle_t* handle,
                     size_t suggested_size,
                     uv_buf_t* buf);
    static void uv_handle_recv_cb(uv_udp_t* handle,
                       ssize_t nread,
                       const uv_buf_t* rcvbuf,
                       const struct sockaddr* addr,
                       unsigned flags);
    static void uv_handle_send_cb(uv_udp_send_t* req, int status);

private:
    session* sess;

    stream_m_type type;

    trans main;
    trans rtcp;
};

class session {
public:
    session(event_loop* el);
    ~session();

    event_loop* loop() { return el; }
    
    void set_peer_session(session* peer) { peer_session_p = peer; }
    session* peer_session() { return peer_session_p; }

    stream* build_stream(stream_m_type type);
    stream* get_stream(stream_m_type type) { return streams[type]; }

    void send(stream_m_type type, const char* buf, ssize_t len, int is_rtcp = 0);

private:
    event_loop* el;
    stream* streams[STREAM_M_TYPE_COUNT];
    session* peer_session_p;
};

class event_loop
{
    friend class stream;
    friend class session;

public:
    event_loop();
    event_loop(const config &);
    ~event_loop();

    static event_loop* default_loop() {
        static event_loop el;
        return &el;
    }

    void run();
    void stop();

    void invoke(std::function<void()> oper);

private:
    static void async_cb(uv_async_t* handle);
    static void exit_cb(uv_async_t* handle);

private:
    char slab[EVENT_LOOP_SLAB_BUF_SIZE];
    uv_loop_t loop;
    
    std::mutex mutex;

    uv_async_t async_handle;
    std::function<void()> async_oper;
    std::condition_variable async_oper_finish;
    std::mutex async_mutex;

    uv_async_t exit_handle;

    std::shared_ptr<std::thread> run_thread;
};

}

#endif