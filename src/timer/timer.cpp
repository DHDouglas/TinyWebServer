#include "timer.h"

#include <unistd.h>
#include <iterator>
#include <cassert>

#include "eventloop.h"
#include "logger.h"
#include "timestamp.h"

using namespace std;


// TimerManager::TimerManager(EventLoop* loop) 
//     : loop_(loop),
//     timerfd_(createTimerfd()),
//     timerfd_channel_(loop_, timerfd_), 
//     timers_()
// {   
//     // 设置timerfd的回调
//     timerfd_channel_.setReadCallback(bind(&TimerManager::handleExpiredTimer, this));
//     timerfd_channel_.enableReading(); 
// };

// TimerManager::~TimerManager() {
//     timerfd_channel_.disableAll(); 
//     timerfd_channel_.removeFromEpoller(); 
//     close(timerfd_);
// }

// int TimerManager::createTimerfd() {
//     int tfd = timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK | TFD_CLOEXEC); 
//     if (tfd < 0) {
//         LOG_SYSFATAL << "TimerManager::create_timerfd() timerfd_create";
//     }
//     return tfd; 
// }

// weak_ptr<Timer> TimerManager::addTimer(TimerCallback cb, Timestamp exp, Duration interval) {
//     // TimeManager是无锁的, 非线程安全, 故必须将`addTimer`操作放在其所属EvenLoop所在线程中执行. 
//     auto ptr_timer = make_shared<Timer>(std::move(cb), exp, interval); 
//     loop_->runInLoop(bind(&TimerManager::addTimerInLoop, this, ptr_timer)); 
//     return ptr_timer; 
// }

// void TimerManager::addTimerInLoop(const shared_ptr<Timer>& ptr_timer) {
//     loop_->assertInLoopThread();  
//     if (insert(ptr_timer)) {
//         checkUpdateTimerfd(); 
//     }
// }

// bool TimerManager::insert(const shared_ptr<Timer>& ptr_timer) {
//     loop_->assertInLoopThread();  
//     Timestamp exp = ptr_timer->getExpiration(); 
//     bool update_timerfd = false; 
//     auto it = timers_.begin();
//     if (it == timers_.end() || exp < it->first) {
//         update_timerfd = true; 
//     }
    
//     auto res = timers_.insert(Entry(exp, ptr_timer)); 
//     assert(res.second); 
//     return update_timerfd; 
// }

// void TimerManager::handleExpiredTimer() {
//     loop_->assertInLoopThread(); 
//     // 1.获取当前时间
//     auto now = Timestamp::now(); 
//     // 2.读取timerfd
//     uint64_t clicks; 
//     ssize_t n = read(timerfd_, &clicks, sizeof(clicks)); 
//     if (n != sizeof(clicks)) {
//         LOG_SYSFATAL << "TimerManager::handleExpiredTimer() read";
//     }
//     // 3.从set中获取&移除已到期的定时器列表, 记入expired.
//     vector<Entry> expired; 
//     Entry sentry = make_pair(Timestamp::now(), 
//         shared_ptr<Timer>(reinterpret_cast<Timer*>(UINTPTR_MAX), [](Timer*){}));  // 哨兵值, 必须自定义删除器, 避免对UINTPTR_MAX地址释放内存.
//     auto it = timers_.lower_bound(sentry);  // 获取指向第一个未到期的Timer的迭代器
//     assert(it == timers_.end() || now < it->first);  
//     std::copy(timers_.begin(), it, back_inserter(expired));  
//     timers_.erase(timers_.begin(), it); 

//     // 4.处理每个到期的定时器: 执行回调
//     LOG_TRACE << "TTimerManager::handleExpiredTimer cnt:" << expired.size();
//     calling_expired_timers_ = true;
//     canceling_timers_.clear(); 
//     for (const auto& p : expired) {
//         p.second->run();   // 执行回调. 
//     }
//     calling_expired_timers_ = false; 

//     // 5.对于周期性事件, 更新到期时间, 重新加入计时. 
//     for (const auto& p : expired) {
//         auto& timer = p.second; 
//         // 若timer在canceling_timers_中, 表明需移除, 故不再重新加入.
//         if (timer->repeatable() && (canceling_timers_.find(timer) == canceling_timers_.end())) {
//             timer->restart(now); 
//             insert(timer); 
//         }
//     }
//     // 全部插入后, 重新取最小到期时间, 作为timerfd到期时间.
//     checkUpdateTimerfd();  
// }


// void TimerManager::checkUpdateTimerfd() {
//     // 根据timers中的最小到期时间, 重设timerfd的到期时间. 
//     // cout << "trigger" << endl; 
//     if (timers_.empty()) return; 
//     auto it = timers_.begin(); 
//     struct timespec ts = it->second->getExpiration().getDurationFromNowAsTimeSpec(); 

//     struct itimerspec new_value;
//     memset(&new_value, 0, sizeof(new_value));
//     new_value.it_value = ts;
//     if (timerfd_settime(timerfd_, 0, &new_value, nullptr) < 0) {
//         LOG_SYSFATAL << "TimerManager::checkUpdateTimerfd() timerfd_settime";
//     }
// }

// void TimerManager::removeTimer(const weak_ptr<Timer>& wk_ptr) {
//     loop_->runInLoop(bind(&TimerManager::removeTimerInLoop, this, wk_ptr)); 
// }

// void TimerManager::removeTimerInLoop(const weak_ptr<Timer>& wk_ptr) {
//     loop_->assertInLoopThread(); 
//     if (shared_ptr<Timer> s_ptr = wk_ptr.lock()) {
//         auto it = timers_.find(Entry(s_ptr->getExpiration(), s_ptr)); 
//         if (it != timers_.end()) {
//             LOG_TRACE << "TTimerManager::removeTimerInLoop remove timer: " << it->second.get();
//             timers_.erase(it);  
//         } else if (calling_expired_timers_) {  // 自注销
//             // 处理自注销的情况——Timer的回调任务的注销该Timer本身, 
//             // 即此时正位于执行handleExpiredTimer的过程, 该Timer已不在timers_中而在expired中.
//             canceling_timers_.insert(s_ptr);  
//         }
//     }
// }

std::atomic<int64_t> Timer::s_numCreated_;

void Timer::restart(Timestamp now)
{
  if (repeat_)
  {
    expiration_ = now + interval_;
  }
  else
  {
    expiration_ = Timestamp::invalid();
  }
}


int createTimerfd()
{
  int timerfd = ::timerfd_create(CLOCK_MONOTONIC,
                                 TFD_NONBLOCK | TFD_CLOEXEC);
  if (timerfd < 0)
  {
    LOG_SYSFATAL << "Failed in timerfd_create";
  }
  return timerfd;
}


void readTimerfd(int timerfd, Timestamp now)
{
  uint64_t howmany;
  ssize_t n = ::read(timerfd, &howmany, sizeof howmany);
  LOG_TRACE << "TimerManager::handleRead() " << howmany << " at " << now.toFormattedString();
  if (n != sizeof howmany)
  {
    LOG_ERROR << "TimerManager::handleRead() reads " << n << " bytes instead of 8";
  }
}

void resetTimerfd(int timerfd, Timestamp expiration)
{
  // wake up loop by timerfd_settime()
  struct itimerspec newValue;
  struct itimerspec oldValue;
  memset(&newValue, 0, sizeof newValue);
  memset(&oldValue, 0, sizeof oldValue);
  newValue.it_value = expiration.getDurationFromNowAsTimeSpec();
  int ret = ::timerfd_settime(timerfd, 0, &newValue, &oldValue);
  if (ret)
  {
    LOG_SYSERR << "timerfd_settime()";
  }
}


TimerManager::TimerManager(EventLoop* loop)
  : loop_(loop),
    timerfd_(createTimerfd()),
    timerfdChannel_(loop, timerfd_),
    timers_(),
    callingExpiredTimers_(false)
{
  timerfdChannel_.setReadCallback(
      std::bind(&TimerManager::handleRead, this));
  // we are always reading the timerfd, we disarm it with timerfd_settime.
  timerfdChannel_.enableReading();
}

TimerManager::~TimerManager()
{
  timerfdChannel_.disableAll();
  timerfdChannel_.removeFromEpoller();
  ::close(timerfd_);
  // do not remove channel, since we're in EventLoop::dtor();
  for (const Entry& timer : timers_)
  {
    delete timer.second;
  }
}

TimerId TimerManager::addTimer(TimerCallback cb,
                             Timestamp when,
                             Duration interval)
{
  Timer* timer = new Timer(std::move(cb), when, interval);
  loop_->runInLoop(
      std::bind(&TimerManager::addTimerInLoop, this, timer));
  return TimerId(timer, timer->sequence());
}

void TimerManager::removeTimer(TimerId timerId)
{
  loop_->runInLoop(
      std::bind(&TimerManager::cancelInLoop, this, timerId));
}

void TimerManager::addTimerInLoop(Timer* timer)
{
  loop_->assertInLoopThread();
  bool earliestChanged = insert(timer);

  if (earliestChanged)
  {
    resetTimerfd(timerfd_, timer->expiration());
  }
}

void TimerManager::cancelInLoop(TimerId timerId)
{
  loop_->assertInLoopThread();
  assert(timers_.size() == activeTimers_.size());
  ActiveTimer timer(timerId.timer_, timerId.sequence_);
  ActiveTimerSet::iterator it = activeTimers_.find(timer);
  if (it != activeTimers_.end())
  {
    size_t n = timers_.erase(Entry(it->first->expiration(), it->first));
    assert(n == 1); (void)n;
    delete it->first; // FIXME: no delete please
    activeTimers_.erase(it);
  }
  else if (callingExpiredTimers_)
  {
    cancelingTimers_.insert(timer);
  }
  assert(timers_.size() == activeTimers_.size());
}

void TimerManager::handleRead()
{
  loop_->assertInLoopThread();
  Timestamp now(Timestamp::now());
  readTimerfd(timerfd_, now);

  std::vector<Entry> expired = getExpired(now);

  callingExpiredTimers_ = true;
  cancelingTimers_.clear();
  // safe to callback outside critical section
  for (const Entry& it : expired)
  {
    it.second->run();
  }
  callingExpiredTimers_ = false;

  reset(expired, now);
}

std::vector<TimerManager::Entry> TimerManager::getExpired(Timestamp now)
{
  assert(timers_.size() == activeTimers_.size());
  std::vector<Entry> expired;
  Entry sentry(now, reinterpret_cast<Timer*>(UINTPTR_MAX));
  TimerList::iterator end = timers_.lower_bound(sentry);
  assert(end == timers_.end() || now < end->first);
  std::copy(timers_.begin(), end, back_inserter(expired));
  timers_.erase(timers_.begin(), end);

  for (const Entry& it : expired)
  {
    ActiveTimer timer(it.second, it.second->sequence());
    size_t n = activeTimers_.erase(timer);
    assert(n == 1); (void)n;
  }

  assert(timers_.size() == activeTimers_.size());
  return expired;
}

void TimerManager::reset(const std::vector<Entry>& expired, Timestamp now)
{
  Timestamp nextExpire;

  for (const Entry& it : expired)
  {
    ActiveTimer timer(it.second, it.second->sequence());
    if (it.second->repeat()
        && cancelingTimers_.find(timer) == cancelingTimers_.end())
    {
      it.second->restart(now);
      insert(it.second);
    }
    else
    {
      // FIXME move to a free list
      delete it.second; // FIXME: no delete please
    }
  }

  if (!timers_.empty())
  {
    nextExpire = timers_.begin()->second->expiration();
  }

  if (nextExpire.isValid())
  {
    resetTimerfd(timerfd_, nextExpire);
  }
}

bool TimerManager::insert(Timer* timer)
{
  loop_->assertInLoopThread();
  assert(timers_.size() == activeTimers_.size());
  bool earliestChanged = false;
  Timestamp when = timer->expiration();
  TimerList::iterator it = timers_.begin();
  if (it == timers_.end() || when < it->first)
  {
    earliestChanged = true;
  }
  {
    std::pair<TimerList::iterator, bool> result
      = timers_.insert(Entry(when, timer));
    assert(result.second); (void)result;
  }
  {
    std::pair<ActiveTimerSet::iterator, bool> result
      = activeTimers_.insert(ActiveTimer(timer, timer->sequence()));
    assert(result.second); (void)result;
  }

  assert(timers_.size() == activeTimers_.size());
  return earliestChanged;
}