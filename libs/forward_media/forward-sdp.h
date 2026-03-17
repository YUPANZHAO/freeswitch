#ifndef FORWARD_SDP_H
#define FORWARD_SDP_H

#include "forward-media.h"

#include <string>
#include <functional>
#include <vector>
#include <sstream>
#include <assert.h>
#include <iostream>

namespace forward_media
{

struct local_host_info
{
    std::string v4;
    std::string v6;
};

std::vector<std::string> split_lines(const std::string& text) {
    std::vector<std::string> lines;
    std::stringstream ss(text);
    std::string line;
    
    while (std::getline(ss, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }

        lines.push_back(line);
    }

    return lines;
}

std::string get_origin_host_from_c(const std::string & line) {
    return line.substr(9);
}

std::string get_origin_host_from_o(const std::string & line) {
    auto p = line.find("IN IP");
    if(p == std::string::npos) return "";
    return line.substr(p + 7);
}

std::string get_origin_host_from_rtcp(const std::string & line) {
    return get_origin_host_from_o(line);
}

std::string modify_o(const std::string & line, const local_host_info & host) {
    auto p = std::string::npos;
    if((p = line.find("IN IP4")) != std::string::npos)
        return line.substr(0, p + 7) + host.v4;
    else if((p = line.find("IN IP6 ")) != std::string::npos)
        return line.substr(0, p + 7) + host.v6;
    return line;
}

std::string modify_c(const std::string & line, const local_host_info & host) {
    if(line.find("IN IP4") != std::string::npos)
        return "c=IN IP4 " + host.v4;
    else if(line.find("IN IP6 ") != std::string::npos)
        return "c=IN IP6 " + host.v6;
    return line;
}

std::string modify_m(const std::string & line, int port) {
    auto p = line.find(" ");
    if(p == std::string::npos) return line;
    auto str = line.substr(p + 1);
    auto q = str.find(" ");
    if(q == std::string::npos) return line;
    return line.substr(0, p + 1) + std::to_string(port) + str.substr(q);
}

std::string modify_rtcp(const std::string & line, int port, const local_host_info & host) {
    if(line.find("IN IP4") != std::string::npos)
        return "a=rtcp:" + std::to_string(port) + " IN IP4 " + host.v4;
    else if(line.find("IN IP6 ") != std::string::npos)
        return "a=rtcp:" + std::to_string(port) + " IN IP6 " + host.v6;
    return "a=rtcp:" + std::to_string(port);
}

int parse_m_port(const std::string & line) {
    auto p = line.find(" ");
    if(p == std::string::npos) return -1;
    auto str = line.substr(p + 1);
    auto q = str.find(" ");
    if(q == std::string::npos) return -1;
    auto port = str.substr(0, q);
    return atoi(port.c_str());
}

int parse_rtcp_port(const std::string & line) {
    auto p = line.find(" ");
    std::string port;
    if(p == std::string::npos) {
        if(line.find("IN IP") != std::string::npos) return -1;
        port = line.substr(7);
    }else {
        port = line.substr(7, p - 7);
    }
    return atoi(port.c_str());
}

std::string parse_and_modify_m(session* sess, const std::vector<std::string> & lines, const std::string & origin_host, const local_host_info & host, bool set_remote_flag, bool build_stream_flag) {
    int m_port = -1, rtcp_port = -1;
    stream_m_type m_type = UNKNOW;

    for(auto & line : lines) {
        if(line.substr(0, 2) == "m=") {
            m_port = parse_m_port(line);
            if(line.find("audio") != std::string::npos) m_type = AUDIO;
            else if(line.find("video") != std::string::npos) m_type = MAIN_VIDEO;
            else if(line.find("UDP/BFCP") != std::string::npos) m_type = BFCP;
            else if(line.find("RTP/WEBRTC") != std::string::npos) m_type = WEBRTC;
        }else if(line.substr(0, 7) == "a=rtcp:") {
            rtcp_port = parse_rtcp_port(line);
        }else if(m_type == UNKNOW && line.find("H224") != std::string::npos) {
            m_type = H224;
        }else if(m_type == MAIN_VIDEO && line.find("slides") != std::string::npos) {
            m_type = SLIDES_VIDEO;
        }
    }

    if(m_port <= -1) return "";
    
    std::stringstream ss;
    if(m_port == 0) {
        for(auto & line : lines) ss << line << "\r\n";
        return ss.str();
    }
    
    if(rtcp_port < 0) rtcp_port = 0;

    int fake_m_port = 0;
    int fake_rtcp_port = 0;

    if(m_type != UNKNOW) {
        sess->loop()->invoke([&]() {
            stream* s = sess->get_stream(m_type);
            if(!s) {
                if(!build_stream_flag) return;

                bool is_ipv6 = (origin_host.find(":") != std::string::npos);
                bool enable_rtcp = (rtcp_port != 0);

                s = sess->build_stream(m_type);
                if(s->alloc(is_ipv6, enable_rtcp) != 0) return;
            }

            if(set_remote_flag && s->set_remote_addr(origin_host.c_str(), m_port, rtcp_port) != 0) return;

            fake_m_port = s->local_main_port();
            fake_rtcp_port = s->local_rtcp_port();
        });
    }

    for(auto & line : lines) {
        if(line.substr(0, 2) == "m=") ss << modify_m(line, fake_m_port) << "\r\n";
        else if(line.substr(0, 7) == "a=rtcp:") ss << modify_rtcp(line, fake_rtcp_port, host) << "\r\n";
        else ss << line << "\r\n";
    }

    return ss.str();
}

std::string parse(session* sess, const std::string & origin_sdp, const local_host_info & host, bool set_remote_flag, bool build_stream_flag) {
    assert(sess);
    if(origin_sdp.empty()) return "";
    
    auto lines = split_lines(origin_sdp);
    std::stringstream new_sdp;

    std::string origin_host = "\r";
    auto iter = lines.begin();
    for(; iter != lines.end(); iter++) {
        auto & line = *iter;
        if(line.substr(0, 2) == "o=") {
            origin_host = get_origin_host_from_o(line);
            new_sdp << modify_o(line, host) << "\r\n";
        }else if(line.substr(0, 2) == "c=") {
            origin_host = get_origin_host_from_c(line);
            new_sdp << modify_c(line, host) << "\r\n";
        }else if(line.substr(0, 2) == "m=") {
            if(origin_host.empty()) return "";

            std::vector<std::string> m_lines;
            m_lines.push_back(line);
            iter++;
            if(iter == lines.end()) iter--;
            else {
                for(; iter != lines.end(); iter++) {
                    if(iter->substr(0, 2) == "m=")
                        break;
                    m_lines.push_back(*iter);
                }
                iter--;
            }

            auto res = parse_and_modify_m(sess, m_lines, origin_host, host, set_remote_flag, build_stream_flag);
            if(res.empty()) return "";
            new_sdp << res;
        }else {
            new_sdp << line << "\r\n";
        }
    }

    return new_sdp.str();
}

std::string parse_and_modify_network_only(const std::string & origin_sdp, const local_host_info & host, const std::vector<std::string>& local_ip_list) {
    if(origin_sdp.empty()) return "";

    auto is_local_ip = [&](const std::string & ip) -> bool {
        for(auto & local_ip : local_ip_list) {
            if(local_ip == ip) return true;
        }
        return false;
    };

    auto lines = split_lines(origin_sdp);
    std::stringstream new_sdp;

    auto iter = lines.begin();
    for(; iter != lines.end(); iter++) {
        auto & line = *iter;
        if(line.substr(0, 2) == "o=") {
            if(is_local_ip(get_origin_host_from_o(line))) {
                new_sdp << modify_o(line, host) << "\r\n";
                continue;
            }
        }else if(line.substr(0, 2) == "c=") {
            if(is_local_ip(get_origin_host_from_c(line))) {
                new_sdp << modify_c(line, host) << "\r\n";
                continue;
            }
        }else if(line.substr(0, 7) == "a=rtcp:") {
            if(is_local_ip(get_origin_host_from_rtcp(line))) {
                new_sdp << modify_rtcp(line, parse_rtcp_port(line), host) << "\r\n";
                continue;
            }
        }

        new_sdp << line << "\r\n";
    }

    return new_sdp.str();
}

}

#endif