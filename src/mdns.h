// src/mdns.h
#pragma once
#include <dns_sd.h>
#include <chrono>
#include <cstdint>
#include <string>

// Advertises _sendspin._tcp through the dns_sd API (Avahi's compat layer).
// The registration talks to avahi-daemon over D-Bus and only moves when
// process() hands it the replies, so the owner must call process() often
// (the main loop does, every iteration). Left unread, the connection's
// queue on the system bus grows until the bus starts rejecting messages.
class MdnsAdvertiser {
 public:
    ~MdnsAdvertiser();
    bool start(const std::string& name, uint16_t port, const std::string& path);
    void stop();
    // Dispatch pending replies without blocking; re-register a while after
    // the registration failed (e.g. avahi-daemon restarted).
    void process();

 private:
    bool register_service();
    static void DNSSD_API on_registered(DNSServiceRef, DNSServiceFlags, DNSServiceErrorType err,
                                        const char* name, const char* type, const char* domain,
                                        void* context);

    DNSServiceRef service_ref_ = nullptr;
    std::string name_;
    std::string path_;
    uint16_t port_ = 0;
    bool started_ = false;
    bool failed_ = false;
    std::chrono::steady_clock::time_point failed_at_{};
};
