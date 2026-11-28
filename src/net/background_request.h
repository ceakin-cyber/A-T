#pragma once

#include <chrono>
#include <functional>
#include <future>
#include <optional>

namespace net {

// One network lookup at a time, run off the calling thread so the UI keeps drawing while the
// request is out (one can take up to its 5-second timeout with no network). Start it, then Poll
// once a frame until it answers. Used for the LOCATION panel's lookups (see net/geolocation.h
// and net/time_zone_lookup.h).
template <typename T> class BackgroundRequest {
  public:
    using Fetcher = std::function<std::optional<T>()>;

    // Starts `fetch` on another thread, unless a lookup is already running. Returns whether one
    // was started.
    bool Start(Fetcher fetch) {
        if (Busy()) {
            return false;
        }
        pending_ = std::async(std::launch::async, std::move(fetch));
        return true;
    }

    // Whether a lookup is running and has not been collected by Poll yet.
    bool Busy() const { return pending_.valid(); }

    // The finished lookup's answer, once: nullopt while it is still running (or none was started);
    // otherwise the lookup's own result, which is itself nullopt if it failed. Never blocks.
    std::optional<std::optional<T>> Poll() {
        if (!pending_.valid() ||
            pending_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
            return std::nullopt;
        }
        return pending_.get();
    }

  private:
    std::future<std::optional<T>> pending_;
};

} // namespace net
