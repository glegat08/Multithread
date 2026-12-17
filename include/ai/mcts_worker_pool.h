#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace mcts
{
	class worker_pool
	{
	public:
		explicit worker_pool(int thread_count);
		~worker_pool();

		worker_pool(const worker_pool&) = delete;
		worker_pool& operator=(const worker_pool&) = delete;

		int thread_count() const;
		void run(const std::function<void(int)>& job, std::atomic<bool>& stop);

	private:
		void worker_main(int index);

		int m_thread_count;
		std::mutex m_mutex;
		std::condition_variable m_work_cv;
		std::condition_variable m_done_cv;
		const std::function<void(int)>* m_job = nullptr;
		uint64_t m_generation = 0;
		int m_running = 0;
		bool m_shutdown = false;
		std::vector<std::thread> m_threads;
	};
}
