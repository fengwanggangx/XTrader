#pragma once

#include "../../request/ai.pb.h"

namespace trader
{
struct AIConversation
{
    std::string id;
    std::string screen_id;

    void Update(const request::ai::ChatResponse& response)
    {
        if (!response.conversation_id().empty() && response.conversation_id() != id)
        {
            id = response.conversation_id();
            screen_id.clear();
        }
        // Only screen results can be referenced by row number in later turns.
        if (response.status() == request::ai::ChatResponse::COMPLETE && response.result().has_stock_list())
        {
            screen_id = response.result().result_id();
        }
    }
};
}
