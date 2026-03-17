#ifndef FORWARD_C_API_H
#define FORWARD_C_API_H

#ifdef __cplusplus
extern "C" {
#endif

typedef void forward_media_session_t;

void forward_media_port_range_init(int port_base, int port_num);

void forward_media_event_loop_run(int network_change_only);
void forward_media_event_loop_stop();

forward_media_session_t* forward_media_session_new();
void forward_media_session_delete(forward_media_session_t*);

int forward_media_parse_invite_sdp(forward_media_session_t* sess, 
                            const char* sdp, 
                            const char* host_v4,
                            const char* host_v6,
                            char* new_sdp);

int forward_media_parse_answer_sdp(forward_media_session_t* sess, 
                            const char* sdp,
                            const char* host_v4,
                            const char* host_v6,
                            char* new_sdp);

void forward_media_bridge(forward_media_session_t* session_a, forward_media_session_t* session_b);

void forward_media_add_local_ip(const char* ip);

int forward_media_parse_and_modify_sdp_network_only(const char* sdp, 
                            const char* host_v4,
                            const char* host_v6,
                            char* new_sdp);

#ifdef __cplusplus
}
#endif

#endif