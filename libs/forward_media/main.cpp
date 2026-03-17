#include "forward-c-api.h"

#include <thread>
#include <iostream>

int main() {
    forward_media_port_range_init(10000, 8);

    forward_media_event_loop_run(0);

    std::thread worker_thread([&]() {
        std::this_thread::sleep_for(std::chrono::seconds(2));

        forward_media_session_t* a = forward_media_session_new();
        forward_media_session_t* b = forward_media_session_new();
    
        forward_media_bridge(a, b); 

        std::string invite = R"(v=0
o=- 0 0 IN IP4 192.168.1.100
s=Test Session
c=IN IP4 192.168.1.100
t=0 0
m=video 5004 RTP/AVP 96
a=rtcp:5005 IN IP4 192.168.1.100
a=rtpmap:96 H264/90000
m=audio 5006 RTP/AVP 97
a=rtcp:5007 IN IP4 192.168.1.100
a=rtpmap:97 PCMU/8000
)";

        char* new_sdp = new char[4000];
        forward_media_parse_invite_sdp(a, invite.c_str(), "127.0.0.1", "::1", new_sdp);
        std::string r(new_sdp);
        std::cout << "fake invite:\n" << r << std::endl;
        
        std::string answer = R"(v=0
o=- 0 0 IN IP4 192.168.1.100
s=Test Session
c=IN IP4 192.168.1.100
t=0 0
m=video 3004 RTP/AVP 96
a=rtcp:3005 IN IP4 192.168.1.100
a=rtpmap:96 H264/90000
m=audio 3006 RTP/AVP 97
a=rtcp:3007 IN IP4 192.168.1.100
a=rtpmap:97 PCMU/8000
)";
        
        forward_media_parse_answer_sdp(b, answer.c_str(), "127.0.0.1", "::1", new_sdp);
        r = new_sdp;
        std::cout << "fake answer:\n" << r << std::endl;
 

        std::this_thread::sleep_for(std::chrono::seconds(2));
    });

    worker_thread.join();

    forward_media_event_loop_stop();

    return 0;
}