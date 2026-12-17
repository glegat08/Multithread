#include "ai/mcts_worker_pool.h"

namespace mcts
{
	worker_pool::worker_pool(int thread_count)
		: m_thread_count(thread_count)
	{
		for (int i = 0; i < thread_count - 1; ++i)
			m_threads.emplace_back([this, i] { worker_main(i); });
	}

	worker_pool::~worker_pool()
	{
		{
			std::scoped_lock lock(m_mutex);
			m_shutdown = true;
		}
		m_work_cv.notify_all();

		for (std::thread& thread : m_threads)
			thread.join();
	}

	int worker_pool::thread_count() const
	{
		return m_thread_count;
	}

	void worker_pool::run(const std::function<void(int)>& job, std::atomic<bool>& stop)
	{
		const int caller_index = static_cast<int>(m_threads.size());
		{
			std::scoped_lock lock(m_mutex);
			m_job = &job;
			m_running = caller_index;
			++m_generation;
		}
		m_work_cv.notify_all();

		job(caller_index);
		stop.store(true, std::memory_order_relaxed);

		std::unique_lock lock(m_mutex);
		m_done_cv.wait(lock, [this] { return m_running == 0; });
		m_job = nullptr;
	}

	void worker_pool::worker_main(int index)
	{
		uint64_t seen_generation = 0;
		while (true)
		{
			const std::function<void(int)>* job = nullptr;
			{
				std::unique_lock lock(m_mutex);
				m_work_cv.wait(lock, [&] { return m_shutdown || m_generation != seen_generation; });
				if (m_shutdown)
					return;
				seen_generation = m_generation;
				job = m_job;
			}

			(*job)(index);

			{
				std::scoped_lock lock(m_mutex);
				--m_running;
				m_done_cv.notify_all();
			}
		}
	}
}
