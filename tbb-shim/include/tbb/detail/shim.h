// Minimal stand-in for oneTBB, for the VCMI AmigaOS / Vampire V4 port.
//
// The 68080 has one core, so data-parallel algorithms (parallel_for, parallel_reduce,
// parallel_invoke) simply run serially in the calling thread.
//
// task_group / task_arena must NOT be serial: VCMI's AsyncRunner runs AI work whose tasks
// block waiting on each other, so a task has to get its own thread. Tasks go to a pool of
// pthreads with big stacks; when every worker is busy (possibly blocked) a new one is
// started instead of queueing, so blocking waits can't deadlock the pool.
//
// Only the API surface VCMI uses is provided.
#pragma once

#include <pthread.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <functional>
#include <iterator>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#ifndef VCMI_TBB_SHIM_STACK
#define VCMI_TBB_SHIM_STACK (1024 * 1024) // AI pathfinding recurses deeply
#endif

namespace tbb
{
inline namespace shim
{

// ---------------------------------------------------------------- ranges / partitioners

template<typename Value>
class blocked_range
{
	Value b, e;
	std::size_t g;

public:
	using const_iterator = Value;
	using size_type = std::size_t;
	blocked_range(Value begin_, Value end_, std::size_t grain = 1) : b(begin_), e(end_), g(grain) {}
	Value begin() const { return b; }
	Value end() const { return e; }
	size_type size() const { return size_type(e - b); }
	bool empty() const { return !(b < e); }
	size_type grainsize() const { return g; }
	bool is_divisible() const { return false; }
};

template<typename RowValue, typename ColValue = RowValue>
class blocked_range2d
{
	blocked_range<RowValue> r;
	blocked_range<ColValue> c;

public:
	blocked_range2d(RowValue rb, RowValue re, std::size_t rg, ColValue cb, ColValue ce, std::size_t cg)
		: r(rb, re, rg), c(cb, ce, cg) {}
	blocked_range2d(RowValue rb, RowValue re, ColValue cb, ColValue ce) : r(rb, re), c(cb, ce) {}
	const blocked_range<RowValue> & rows() const { return r; }
	const blocked_range<ColValue> & cols() const { return c; }
	bool empty() const { return r.empty() || c.empty(); }
	bool is_divisible() const { return false; }
};

struct simple_partitioner {};
struct auto_partitioner {};
struct static_partitioner {};
class affinity_partitioner {};

// ---------------------------------------------------------------- algorithms (serial)

template<typename Range, typename Body>
void parallel_for(const Range & range, const Body & body) { body(range); }

template<typename Range, typename Body, typename Partitioner>
void parallel_for(const Range & range, const Body & body, const Partitioner &) { body(range); }

template<typename Range, typename Body>
	requires std::is_integral_v<Range>
void parallel_for(Range first, Range last, const Body & body)
{
	for(Range i = first; i < last; ++i)
		body(i);
}

template<typename Index, typename Body>
	requires std::is_integral_v<Index>
void parallel_for(Index first, Index last, Index step, const Body & body)
{
	for(Index i = first; i < last; i += step)
		body(i);
}

template<typename Range, typename Value, typename RealBody, typename Reduction>
Value parallel_reduce(const Range & range, const Value & identity, const RealBody & body, const Reduction & reduction)
{
	return reduction(identity, body(range, identity));
}

template<typename Range, typename Value, typename RealBody, typename Reduction, typename Partitioner>
Value parallel_reduce(const Range & range, const Value & identity, const RealBody & body, const Reduction & reduction, const Partitioner &)
{
	return reduction(identity, body(range, identity));
}

template<typename Range, typename Body>
	requires requires(Body & b, const Range & r) { b(r); }
void parallel_reduce(const Range & range, Body & body) { body(range); }

template<typename... Fs>
void parallel_invoke(Fs &&... fs) { (std::forward<Fs>(fs)(), ...); }

// ---------------------------------------------------------------- thread pool

namespace detail
{
class pool
{
	std::mutex m;
	std::condition_variable cv;
	std::deque<std::function<void()>> queue;
	std::condition_variable allGone;
	int idle = 0;     // workers waiting for a job
	int starting = 0; // spawned, not yet waiting
	int alive = 0;
	bool stopping = false;

	static void * entry(void * self)
	{
		static_cast<pool *>(self)->worker();
		return nullptr;
	}

	void worker()
	{
		std::unique_lock lock(m);
		--starting;
		for(;;)
		{
			++idle;
			bool woken = cv.wait_for(lock, std::chrono::seconds(1), [this] { return stopping || !queue.empty(); });
			--idle;
			if(!woken || queue.empty())
				break; // idle too long, or stopping
			auto job = std::move(queue.front());
			queue.pop_front();
			lock.unlock();
			job();
			lock.lock();
		}
		if(--alive == 0)
			allGone.notify_all();
	}

	void spawn() // called with m held
	{
		pthread_attr_t attr;
		pthread_attr_init(&attr);
		pthread_attr_setstacksize(&attr, VCMI_TBB_SHIM_STACK);
		pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
		pthread_t t;
		if(pthread_create(&t, &attr, &pool::entry, this) != 0)
			std::terminate();
		pthread_attr_destroy(&attr);
		++alive;
		++starting;
	}

	// AmigaOS libpthread's exit handler waits for every thread, and runs before static
	// destructors, so idle workers retire on their own (see worker) for the program to exit.
	~pool()
	{
		std::unique_lock lock(m);
		stopping = true;
		cv.notify_all();
		allGone.wait(lock, [this] { return alive == 0; });
	}

public:
	static pool & instance()
	{
		static pool p;
		return p;
	}

	void submit(std::function<void()> job)
	{
		{
			std::lock_guard lock(m);
			queue.push_back(std::move(job));
			// every queued job needs a free worker; if they're all busy (or blocked), add one
			if(idle + starting < static_cast<int>(queue.size()))
				spawn();
		}
		cv.notify_one();
	}
};
} // namespace detail

// ---------------------------------------------------------------- task_group / arena

class task_group;

class task_handle
{
	friend class task_group;
	friend class task_arena;
	std::function<void()> fn;

public:
	task_handle() = default;
	task_handle(task_handle &&) = default;
	task_handle & operator=(task_handle &&) = default;
	explicit operator bool() const { return static_cast<bool>(fn); }
};

enum task_group_status { not_complete, complete, canceled };

class task_group
{
	struct state
	{
		std::mutex m;
		std::condition_variable cv;
		int pending = 0;
	};
	std::shared_ptr<state> s = std::make_shared<state>();

	std::function<void()> wrap(std::function<void()> f)
	{
		{
			std::lock_guard lock(s->m);
			++s->pending;
		}
		return [st = s, f = std::move(f)]() {
			f();
			std::lock_guard lock(st->m);
			if(--st->pending == 0)
				st->cv.notify_all();
		};
	}

public:
	task_group() = default;
	task_group(const task_group &) = delete;
	~task_group() { wait(); }

	template<typename F>
	void run(F && f) { detail::pool::instance().submit(wrap(std::function<void()>(std::forward<F>(f)))); }

	void run(task_handle && h) { detail::pool::instance().submit(std::move(h.fn)); }

	template<typename F>
	task_handle defer(F && f)
	{
		task_handle h;
		h.fn = wrap(std::function<void()>(std::forward<F>(f)));
		return h;
	}

	template<typename F>
	task_group_status run_and_wait(F && f)
	{
		std::forward<F>(f)();
		return wait();
	}

	task_group_status wait()
	{
		std::unique_lock lock(s->m);
		s->cv.wait(lock, [this] { return s->pending == 0; });
		return complete;
	}

	void cancel() {}
};

class task_arena
{
	int conc;

public:
	static constexpr int automatic = -1;
	explicit task_arena(int max_concurrency = automatic, unsigned = 1) : conc(max_concurrency) {}
	void initialize() {}
	void initialize(int max_concurrency, unsigned = 1) { conc = max_concurrency; }
	int max_concurrency() const { return conc > 0 ? conc : 1; }

	template<typename F>
	auto execute(F && f) -> decltype(f()) { return std::forward<F>(f)(); }

	template<typename F>
	void enqueue(F && f) { detail::pool::instance().submit(std::function<void()>(std::forward<F>(f))); }

	void enqueue(task_handle && h) { detail::pool::instance().submit(std::move(h.fn)); }
};

namespace this_task_arena
{
inline int max_concurrency() { return 1; }
inline int current_thread_index() { return 0; }
} // namespace this_task_arena

class global_control
{
public:
	enum parameter { max_allowed_parallelism, thread_stack_size, terminate_on_exception, scheduler_handle, parameter_max };
	global_control(parameter, std::size_t) {}
	static std::size_t active_value(parameter p) { return p == max_allowed_parallelism ? 1 : 0; }
};

// ---------------------------------------------------------------- containers (mutex-guarded)

template<typename T, typename Alloc = std::allocator<T>>
class concurrent_vector
{
	std::deque<T> d; // deque keeps element addresses stable on growth, like concurrent_vector
	mutable std::mutex m;

public:
	using value_type = T;
	using size_type = std::size_t;
	using reference = T &;
	using const_reference = const T &;
	using iterator = typename std::deque<T>::iterator;
	using const_iterator = typename std::deque<T>::const_iterator;

	concurrent_vector() = default;
	explicit concurrent_vector(size_type n) : d(n) {}
	concurrent_vector(size_type n, const T & v) : d(n, v) {}
	template<typename It>
	concurrent_vector(It first, It last) : d(first, last) {}
	concurrent_vector(std::initializer_list<T> il) : d(il) {}
	concurrent_vector(const concurrent_vector & o) : d(o.d) {}
	concurrent_vector(concurrent_vector && o) noexcept : d(std::move(o.d)) {}
	concurrent_vector & operator=(const concurrent_vector & o) { d = o.d; return *this; }
	concurrent_vector & operator=(concurrent_vector && o) noexcept { d = std::move(o.d); return *this; }

	iterator push_back(const T & v) { std::lock_guard l(m); d.push_back(v); return std::prev(d.end()); }
	iterator push_back(T && v) { std::lock_guard l(m); d.push_back(std::move(v)); return std::prev(d.end()); }
	template<typename... A>
	iterator emplace_back(A &&... a) { std::lock_guard l(m); d.emplace_back(std::forward<A>(a)...); return std::prev(d.end()); }
	iterator grow_by(size_type n) { std::lock_guard l(m); auto old = d.size(); d.resize(old + n); return d.begin() + old; }
	iterator grow_to_at_least(size_type n) { std::lock_guard l(m); if(d.size() < n) d.resize(n); return d.begin(); }

	void resize(size_type n) { d.resize(n); }
	void resize(size_type n, const T & v) { d.resize(n, v); }
	void reserve(size_type) {}
	void shrink_to_fit() { d.shrink_to_fit(); }
	void clear() { d.clear(); }
	size_type size() const { return d.size(); }
	bool empty() const { return d.empty(); }
	T & operator[](size_type i) { return d[i]; }
	const T & operator[](size_type i) const { return d[i]; }
	T & at(size_type i) { return d.at(i); }
	const T & at(size_type i) const { return d.at(i); }
	T & front() { return d.front(); }
	T & back() { return d.back(); }
	const T & front() const { return d.front(); }
	const T & back() const { return d.back(); }
	iterator begin() { return d.begin(); }
	iterator end() { return d.end(); }
	const_iterator begin() const { return d.begin(); }
	const_iterator end() const { return d.end(); }
	const_iterator cbegin() const { return d.cbegin(); }
	const_iterator cend() const { return d.cend(); }
	void swap(concurrent_vector & o) { d.swap(o.d); }
};

template<typename Key>
struct tbb_hash_compare
{
	static std::size_t hash(const Key & k) { return std::hash<Key>()(k); }
	static bool equal(const Key & a, const Key & b) { return a == b; }
};

// Accessors hold the map's lock for their lifetime (coarser than TBB's per-element locks,
// but correct; on one core contention is rare).
template<typename Key, typename T, typename HashCompare = tbb_hash_compare<Key>, typename Alloc = void>
class concurrent_hash_map
{
	struct hasher
	{
		std::size_t operator()(const Key & k) const { return HashCompare().hash(k); }
	};
	struct key_equal
	{
		bool operator()(const Key & a, const Key & b) const { return HashCompare().equal(a, b); }
	};
	using map_t = std::unordered_map<Key, T, hasher, key_equal>;
	map_t map;
	mutable std::recursive_mutex m;

public:
	using key_type = Key;
	using mapped_type = T;
	using value_type = typename map_t::value_type;
	using entry_type = typename map_t::value_type;
	using size_type = std::size_t;
	using iterator = typename map_t::iterator;
	using const_iterator = typename map_t::const_iterator;

	class const_accessor
	{
		friend class concurrent_hash_map;

	protected:
		std::unique_lock<std::recursive_mutex> lock;
		entry_type * item = nullptr;

	public:
		using value_type = const entry_type;
		const_accessor() = default;
		~const_accessor() { release(); }
		bool empty() const { return item == nullptr; }
		void release()
		{
			item = nullptr;
			if(lock.owns_lock())
				lock.unlock();
		}
		const entry_type & operator*() const { return *item; }
		const entry_type * operator->() const { return item; }
	};

	class accessor : public const_accessor
	{
	public:
		using value_type = entry_type;
		entry_type & operator*() const { return *this->item; }
		entry_type * operator->() const { return this->item; }
	};

	concurrent_hash_map() = default;
	concurrent_hash_map(const concurrent_hash_map & o) : map(o.map) {}
	concurrent_hash_map & operator=(const concurrent_hash_map & o) { map = o.map; return *this; }

	bool find(const_accessor & a, const Key & k) const
	{
		a.release();
		a.lock = std::unique_lock(m);
		auto it = const_cast<map_t &>(map).find(k);
		if(it == map.end())
		{
			a.lock.unlock();
			return false;
		}
		a.item = &*it;
		return true;
	}
	bool find(accessor & a, const Key & k) { return find(static_cast<const_accessor &>(a), k); }

	bool insert(const_accessor & a, const Key & k)
	{
		a.release();
		a.lock = std::unique_lock(m);
		auto [it, inserted] = map.try_emplace(k);
		a.item = &*it;
		return inserted;
	}
	bool insert(accessor & a, const Key & k) { return insert(static_cast<const_accessor &>(a), k); }
	bool insert(const_accessor & a, const value_type & v)
	{
		a.release();
		a.lock = std::unique_lock(m);
		auto [it, inserted] = map.insert(v);
		a.item = &*it;
		return inserted;
	}
	bool insert(accessor & a, const value_type & v) { return insert(static_cast<const_accessor &>(a), v); }
	bool insert(const value_type & v) { std::lock_guard l(m); return map.insert(v).second; }
	bool insert(value_type && v) { std::lock_guard l(m); return map.insert(std::move(v)).second; }
	template<typename... A>
	bool emplace(A &&... a) { std::lock_guard l(m); return map.emplace(std::forward<A>(a)...).second; }

	bool erase(const Key & k) { std::lock_guard l(m); return map.erase(k) > 0; }
	bool erase(const_accessor & a)
	{
		if(a.empty())
			return false;
		Key k = a.item->first;
		a.item = nullptr;
		map.erase(k); // lock still held by the accessor
		a.release();
		return true;
	}
	size_type count(const Key & k) const { std::lock_guard l(m); return map.count(k); }
	size_type size() const { std::lock_guard l(m); return map.size(); }
	bool empty() const { std::lock_guard l(m); return map.empty(); }
	void clear() { std::lock_guard l(m); map.clear(); }
	void rehash(size_type n = 0) { std::lock_guard l(m); map.rehash(n); }
	void swap(concurrent_hash_map & o) { std::scoped_lock l(m, o.m); map.swap(o.map); }
	// iteration is not thread-safe in TBB either
	iterator begin() { return map.begin(); }
	iterator end() { return map.end(); }
	const_iterator begin() const { return map.begin(); }
	const_iterator end() const { return map.end(); }
};

template<typename Key, typename Hash = std::hash<Key>, typename KeyEqual = std::equal_to<Key>, typename Alloc = std::allocator<Key>>
class concurrent_unordered_set
{
	std::unordered_set<Key, Hash, KeyEqual> s;
	mutable std::mutex m;

public:
	using iterator = typename std::unordered_set<Key, Hash, KeyEqual>::iterator;
	using const_iterator = typename std::unordered_set<Key, Hash, KeyEqual>::const_iterator;
	using value_type = Key;
	concurrent_unordered_set() = default;
	concurrent_unordered_set(const concurrent_unordered_set & o) : s(o.s) {}
	std::pair<iterator, bool> insert(const Key & k) { std::lock_guard l(m); return s.insert(k); }
	std::pair<iterator, bool> insert(Key && k) { std::lock_guard l(m); return s.insert(std::move(k)); }
	template<typename... A>
	std::pair<iterator, bool> emplace(A &&... a) { std::lock_guard l(m); return s.emplace(std::forward<A>(a)...); }
	iterator find(const Key & k) { std::lock_guard l(m); return s.find(k); }
	const_iterator find(const Key & k) const { std::lock_guard l(m); return s.find(k); }
	std::size_t count(const Key & k) const { std::lock_guard l(m); return s.count(k); }
	bool contains(const Key & k) const { std::lock_guard l(m); return s.contains(k); }
	std::size_t size() const { std::lock_guard l(m); return s.size(); }
	bool empty() const { std::lock_guard l(m); return s.empty(); }
	void clear() { std::lock_guard l(m); s.clear(); }
	std::size_t unsafe_erase(const Key & k) { std::lock_guard l(m); return s.erase(k); }
	iterator begin() { return s.begin(); }
	iterator end() { return s.end(); }
	const_iterator begin() const { return s.begin(); }
	const_iterator end() const { return s.end(); }
};

template<typename T, typename Alloc = std::allocator<T>>
class concurrent_queue
{
	std::deque<T> q;
	mutable std::mutex m;

public:
	using value_type = T;
	void push(const T & v) { std::lock_guard l(m); q.push_back(v); }
	void push(T && v) { std::lock_guard l(m); q.push_back(std::move(v)); }
	template<typename... A>
	void emplace(A &&... a) { std::lock_guard l(m); q.emplace_back(std::forward<A>(a)...); }
	bool try_pop(T & out)
	{
		std::lock_guard l(m);
		if(q.empty())
			return false;
		out = std::move(q.front());
		q.pop_front();
		return true;
	}
	bool empty() const { std::lock_guard l(m); return q.empty(); }
	std::size_t unsafe_size() const { std::lock_guard l(m); return q.size(); }
	void clear() { std::lock_guard l(m); q.clear(); }
};

template<typename T>
class enumerable_thread_specific
{
	std::mutex m;
	std::unordered_map<std::thread::id, std::unique_ptr<T>> slots;
	std::function<T()> make;

public:
	enumerable_thread_specific() : make([] { return T(); }) {}
	explicit enumerable_thread_specific(const T & init) : make([init] { return init; }) {}
	template<typename F>
		requires std::is_invocable_r_v<T, F>
	explicit enumerable_thread_specific(F f) : make(std::move(f)) {}

	T & local()
	{
		std::lock_guard l(m);
		auto & p = slots[std::this_thread::get_id()];
		if(!p)
			p = std::make_unique<T>(make());
		return *p;
	}
	T & local(bool & exists)
	{
		std::lock_guard l(m);
		auto & p = slots[std::this_thread::get_id()];
		exists = static_cast<bool>(p);
		if(!p)
			p = std::make_unique<T>(make());
		return *p;
	}
	template<typename F>
	void combine_each(F f)
	{
		std::lock_guard l(m);
		for(auto & kv : slots)
			f(*kv.second);
	}
	template<typename F>
	T combine(F f)
	{
		std::lock_guard l(m);
		std::optional<T> acc;
		for(auto & kv : slots)
			acc = acc ? f(*acc, *kv.second) : *kv.second;
		return acc ? *acc : make();
	}
	std::size_t size() const { return slots.size(); }
	void clear() { std::lock_guard l(m); slots.clear(); }
};

} // namespace shim
} // namespace tbb
