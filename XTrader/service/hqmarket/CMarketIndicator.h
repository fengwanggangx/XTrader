#pragma once
#include "defines_hqmarket.h"

struct CMacd
{
	double m_difference{ 0 };
	double m_signal{ 0 };
	double m_histogram{ 0 };
};

class CMarketIndicator
{
public:
	static std::vector<CMacd> Macd(const std::vector<CMarketBar>& bars)
	{
		std::vector<CMacd> result;
		if (bars.empty())
		{
			return result;
		}
		result.reserve(bars.size());
		double fast = bars.front().m_fClose;
		double slow = fast;
		double signal = 0;
		for (const auto& v : bars)
		{
			fast += (v.m_fClose - fast) * 2 / 13;
			slow += (v.m_fClose - slow) * 2 / 27;
			double diff = fast - slow;
			signal += (diff - signal) * 2 / 10;
			result.emplace_back(CMacd{ diff, signal, 2 * (diff - signal) });
		}
		return result;
	}
};
