#include "forward-c-api.h"

#include "forward-sdp.h"

using namespace forward_media;

static bool running = false;
static bool net_only = false;
static std::vector<std::string> local_ip_list;

struct forward_media_session {
    session* sess;
};

void forward_media_port_range_init(int port_base, int port_num) {
    config cfg;
    cfg.port_base = port_base;
    cfg.port_num = port_num;
    forward_media_config_set(cfg);
}

void forward_media_event_loop_run(int network_change_only) {
    running = true;
    if(network_change_only) {
        net_only = true;
        return;
    }
    net_only = false;
    event_loop::default_loop()->run();
}

void forward_media_event_loop_stop() {
    if(net_only) return;
    event_loop::default_loop()->stop();
}

forward_media_session_t* forward_media_session_new() {
    if(!running) return NULL; 
    forward_media_session* s = new forward_media_session;
    s->sess = NULL;
    if(net_only) return s;
    s->sess = new session(event_loop::default_loop());
    return s;
}

void forward_media_session_delete(forward_media_session_t* s) {
    if(!s) return;
    forward_media_session* session = (forward_media_session*) s;
    if(session->sess) delete session->sess;
    delete session;
}

int forward_media_parse_invite_sdp(forward_media_session_t* s, 
                            const char* sdp, 
                            const char* host_v4,
                            const char* host_v6,
                            char* new_sdp) {
    if(net_only) {
        return forward_media_parse_and_modify_sdp_network_only(sdp, host_v4, host_v6, new_sdp);
    }

    forward_media_session* session = (forward_media_session*) s;
    if(!session || !session->sess || !session->sess->peer_session()) return -1;

    local_host_info host;
    host.v4 = host_v4 ? host_v4 : "0.0.0.0";
    host.v6 = host_v6 ? host_v6 : "::1";

    if(parse(session->sess->peer_session(), sdp, host, true, true).empty()) return -1;
    std::string new_sdp_str = parse(session->sess, sdp, host, false, true);
    if(new_sdp_str.empty()) return -1;

    if(new_sdp) {
        memcpy(new_sdp, new_sdp_str.data(), new_sdp_str.length());
        new_sdp[new_sdp_str.length()] = '\0';
    }

    return 0;
}

int forward_media_parse_answer_sdp(forward_media_session_t* s, 
                            const char* sdp, 
                            const char* host_v4,
                            const char* host_v6,
                            char* new_sdp) {
    if(net_only) {
        return forward_media_parse_and_modify_sdp_network_only(sdp, host_v4, host_v6, new_sdp);
    }

    forward_media_session* session = (forward_media_session*) s;
    if(!session || !session->sess || !session->sess->peer_session()) return -1;

    local_host_info host;
    host.v4 = host_v4 ? host_v4 : "0.0.0.0";
    host.v6 = host_v6 ? host_v6 : "::1";

    if(parse(session->sess->peer_session(), sdp, host, true, false).empty()) return -1;
    std::string new_sdp_str = parse(session->sess, sdp, host, false, false);
    if(new_sdp_str.empty()) return -1;

    if(new_sdp) {
        memcpy(new_sdp, new_sdp_str.data(), new_sdp_str.length());
        new_sdp[new_sdp_str.length()] = '\0';
    }

    return 0;
}

void forward_media_bridge(forward_media_session_t* a, forward_media_session_t* b) {
    if(!running) return;
    forward_media_session* session_a = (forward_media_session*) a;
    forward_media_session* session_b = (forward_media_session*) b;
    if(session_a == NULL || session_b == NULL) return;
    if(session_a->sess == NULL || session_b->sess == NULL) return;
    event_loop::default_loop()->invoke([&]() {
        session_a->sess->set_peer_session(session_b->sess);
        session_b->sess->set_peer_session(session_a->sess);
    });
}

void forward_media_add_local_ip(const char* ip) {
    if(!ip) return;
    local_ip_list.push_back(ip);
}

int forward_media_parse_and_modify_sdp_network_only(const char* sdp, 
                            const char* host_v4,
                            const char* host_v6,
                            char* new_sdp) {
    if(sdp == NULL) return -1;

    local_host_info host;
    host.v4 = host_v4 ? host_v4 : "0.0.0.0";
    host.v6 = host_v6 ? host_v6 : "::1";

    std::string new_sdp_str = parse_and_modify_network_only(sdp, host, local_ip_list);
    if(new_sdp_str.empty()) return -1;

    if(new_sdp) {
        memcpy(new_sdp, new_sdp_str.data(), new_sdp_str.length());
        new_sdp[new_sdp_str.length()] = '\0';
    }

    return 0;
}