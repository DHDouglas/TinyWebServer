#pragma once

#include <cstdint>
#include <sys/timerfd.h>
#include <functional>
#include <utility>
#include <set>
#include <memory>
#include <atomic>
#include <string.h>
#include <cstdio>
#include <iostream>

#include "channel.h"
#include "timestamp.h"
 
using TimerCallback = std::function<void()>; 
using Duration = Timestamp::Duration; 

class EventLoop; 

// class Timer {
// public:
//     Timer(TimerCallback cb, Timestamp exp, Duration interval) 
//         : callback_(cb), expiration_(exp), interval_(interval) {}
//     // ~Timer();

//     void run() const {  callback_();  }
//     void restart(const Timestamp& now) {
//         if (repeatable()) {
//             expiration_ = now + interval_;
//         } else {
//             expiration_ = Timestamp::invalid();
//         }
//     }

//     Timestamp getExpiration() const {  return expiration_; }
//     bool repeatable() { return interval_ != Duration(0); }

// private:
//     TimerCallback callback_;   // 定时器回调任务
//     Timestamp expiration_;     // 过期时间
//     Duration interval_;        // 回调间隔
// };


// class TimerManager {
// private:
//     using Entry = std::pair<Timestamp, std::shared_ptr<Timer>>;
//     using TimerList = std::set<Entry>; 
//     using ActiveTimerSet = std::set<std::shared_ptr<Timer>>; 

// public: 
//     TimerManager(EventLoop* loop);
//     ~TimerManager();

//     std::weak_ptr<Timer> addTimer(TimerCallback cb, Timestamp when, Duration interval); 
//     void removeTimer(const std::weak_ptr<Timer>& wk_ptr_timer); 

// private:
//     void addTimerInLoop(const std::shared_ptr<Timer>& ptr_timer); 
//     bool insert(const std::shared_ptr<Timer>& ptr_timer);  // 插入timer, 返回是否需要更新timerfd
//     void removeTimerInLoop(const std::weak_ptr<Timer>& wk_ptr_timer);  
//     void handleExpiredTimer();    // timerfd触发事件时, 处理到期的定时器事件
//     void checkUpdateTimerfd();    // 检查是否需要更新timerfd的到期时间.
//     int createTimerfd();

// private:
//     EventLoop* loop_;
//     int timerfd_;
//     Channel timerfd_channel_; 
//     TimerList timers_; 
    
//     ActiveTimerSet  canceling_timers_;   // 暂存需要被撤销的Timer. 
//     std::atomic<bool> calling_expired_timers_;  
// };


#include <atomic>

class Timer
{
 public:
  Timer(TimerCallback cb, Timestamp when, Duration interval)
    : callback_(std::move(cb)),
      expiration_(when),
      interval_(interval),
      repeat_(interval > Duration(0)),
      sequence_(++s_numCreated_)
  { }

  void run() const
  {
    callback_();
  }

  Timestamp expiration() const  { return expiration_; }
  bool repeat() const { return repeat_; }
  int64_t sequence() const { return sequence_; }

  void restart(Timestamp now);

  static int64_t numCreated() { return s_numCreated_.load(); }

 private:
  const TimerCallback callback_;
  Timestamp expiration_;
  const Duration interval_;
  const bool repeat_;
  const int64_t sequence_;

  static std::atomic<int64_t> s_numCreated_;
};

class TimerId
{
 public:
  TimerId()
    : timer_(NULL),
      sequence_(0)
  {
  }

  TimerId(Timer* timer, int64_t seq)
    : timer_(timer),
      sequence_(seq)
  {
  }

  // default copy-ctor, dtor and assignment are okay

  friend class TimerManager;

 private:
  Timer* timer_;
  int64_t sequence_;
};

///
/// A best efforts timer queue.
/// No guarantee that the callback will be on time.
///
class TimerManager
{
 public:
  explicit TimerManager(EventLoop* loop);
  ~TimerManager();

  ///
  /// Schedules the callback to be run at given time,
  /// repeats if @c interval > 0.0.
  ///
  /// Must be thread safe. Usually be called from other threads.
  TimerId addTimer(TimerCallback cb,
                   Timestamp when,
                   Duration interval);

  void removeTimer(TimerId timerId);

 private:

  // FIXME: use unique_ptr<Timer> instead of raw pointers.
  // This requires heterogeneous comparison lookup (N3465) from C++14
  // so that we can find an T* in a set<unique_ptr<T>>.
  typedef std::pair<Timestamp, Timer*> Entry;
  typedef std::set<Entry> TimerList;
  typedef std::pair<Timer*, int64_t> ActiveTimer;
  typedef std::set<ActiveTimer> ActiveTimerSet;

  void addTimerInLoop(Timer* timer);
  void cancelInLoop(TimerId timerId);
  // called when timerfd alarms
  void handleRead();
  // move out all expired timers
  std::vector<Entry> getExpired(Timestamp now);
  void reset(const std::vector<Entry>& expired, Timestamp now);

  bool insert(Timer* timer);

  EventLoop* loop_;
  const int timerfd_;
  Channel timerfdChannel_;
  // Timer list sorted by expiration
  TimerList timers_;

  // for cancel()
  ActiveTimerSet activeTimers_;
  bool callingExpiredTimers_; /* atomic */
  ActiveTimerSet cancelingTimers_;
};