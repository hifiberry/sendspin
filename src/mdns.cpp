// src/mdns.cpp
#include "mdns.h"
#include <arpa/inet.h>
#include <cstdio>
#include <poll.h>

namespace {
constexpr auto kRetryDelay = std::chrono::seconds(5);
}

MdnsAdvertiser::~MdnsAdvertiser() { stop(); }

bool MdnsAdvertiser::start(const std::string& name, uint16_t port, const std::string& path) {
    name_ = name;
    port_ = port;
    path_ = path;
    started_ = true;
    return register_service();
}

bool MdnsAdvertiser::register_service() {
    TXTRecordRef txt;
    TXTRecordCreate(&txt, 0, nullptr);
    TXTRecordSetValue(&txt, "path", static_cast<uint8_t>(path_.size()), path_.c_str());
    TXTRecordSetValue(&txt, "name", static_cast<uint8_t>(name_.size()), name_.c_str());

    DNSServiceErrorType err = DNSServiceRegister(
        &service_ref_, 0, 0, name_.c_str(), "_sendspin._tcp", nullptr, nullptr,
        htons(port_), TXTRecordGetLength(&txt), TXTRecordGetBytesPtr(&txt),
        &MdnsAdvertiser::on_registered, this);

    TXTRecordDeallocate(&txt);
    if (err != kDNSServiceErr_NoError) {
        std::fprintf(stderr, "mdns: register failed: %d\n", err);
        service_ref_ = nullptr;
        failed_ = true;
        failed_at_ = std::chrono::steady_clock::now();
        return false;
    }
    failed_ = false;
    std::fprintf(stderr, "mdns: advertising _sendspin._tcp:%u (%s)\n", port_, name_.c_str());
    return true;
}

void MdnsAdvertiser::stop() {
    if (service_ref_) { DNSServiceRefDeallocate(service_ref_); service_ref_ = nullptr; }
    started_ = false;
}

void MdnsAdvertiser::process() {
    if (!started_) return;

    if (failed_) {
        if (std::chrono::steady_clock::now() - failed_at_ < kRetryDelay) return;
        if (service_ref_) { DNSServiceRefDeallocate(service_ref_); service_ref_ = nullptr; }
        register_service();
        return;
    }
    if (!service_ref_) return;

    int fd = DNSServiceRefSockFD(service_ref_);
    if (fd < 0) return;
    for (;;) {
        pollfd pfd{fd, POLLIN, 0};
        if (::poll(&pfd, 1, 0) <= 0 || !(pfd.revents & POLLIN)) return;
        if (DNSServiceProcessResult(service_ref_) != kDNSServiceErr_NoError) {
            std::fprintf(stderr, "mdns: lost the registration, retrying\n");
            failed_ = true;
            failed_at_ = std::chrono::steady_clock::now();
            return;
        }
        if (failed_) return;  // the callback reported an error
    }
}

void DNSSD_API MdnsAdvertiser::on_registered(DNSServiceRef, DNSServiceFlags, DNSServiceErrorType err,
                                             const char* name, const char*, const char*,
                                             void* context) {
    auto* self = static_cast<MdnsAdvertiser*>(context);
    if (err == kDNSServiceErr_NoError) {
        std::fprintf(stderr, "mdns: registered as %s\n", name ? name : "?");
        return;
    }
    std::fprintf(stderr, "mdns: registration error %d, retrying\n", err);
    self->failed_ = true;
    self->failed_at_ = std::chrono::steady_clock::now();
}
