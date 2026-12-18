#include "../XTrader/debugbar/CDebugBarCenter.h"
#include "../XTrader/request/request.pb.h"
#include <atomic>
#include <cstdio>
#include <thread>

int main()
{
	using namespace std::chrono;
	DebugBar::Start();
	DebugBar::SetCapture(true, false);
	std::atomic<int> finished{ 0 };
	steady_clock::time_point start = steady_clock::now();
	std::vector<std::thread> threads;
	for (int i = 0; i < 4; ++i)
	{
		threads.emplace_back([&finished, start]()
		{
			CRequest push;
			push.SetId(0);
			push.SetType(_TyRequest::MARKET_QUOTE_PUSH);
			_TyQuoteData quote;
			quote.set_last_price(12345);
			quote.set_volume(500);
			push.SetData(quote);
			for (int tick = 1; tick <= 30000; ++tick)
			{
				for (int j = 0; j < 25; ++j)
				{
					DebugBar::Record(push, DebugKind::Receive, 1);
				}
				std::this_thread::sleep_until(start + milliseconds(10 * tick));
			}
			++finished;
		});
	}
	uint64_t received = 0;
	while (finished.load() < 4)
	{
		std::this_thread::sleep_for(milliseconds(100));
		received += DebugBar::TakeBatch().size();
	}
	for (auto& thread : threads)
	{
		thread.join();
	}
	DebugBar::Log(4, "Test", "failure");
	bool found = false;
	for (int i = 0; i < 200 && !found; ++i)
	{
		for (const auto& item : DebugBar::TakeBatch())
		{
			if (4 == item.m_level)
			{
				found = true;
			}
			else
			{
				++received;
			}
		}
		std::this_thread::sleep_for(milliseconds(5));
	}
	uint64_t dropped = DebugBar::Dropped();
	DebugBar::Stop();
	std::printf("seconds=%lld received=%llu dropped=%llu error retained=%d\n", duration_cast<seconds>(steady_clock::now() - start).count(), received, dropped, found);
	return found && 3000000 == received + dropped && dropped > 0 && DebugBar::TakeBatch().empty() ? 0 : 1;
}
