#include "host/ShmProxy.h"

ShmProxy::ShmProxy(const std::string& filterName,
                   PluginProcessManager& mgr,
                   ShmProxyConfig config)
    : filterName_(filterName)
    , mgr_(mgr)
    , config_(config) {}

std::vector<char> ShmProxy::serializeContext(const Context& ctx) const {
    return ctx.serialize();
}

Context ShmProxy::deserializeContext(const std::vector<char>& data) const {
    return Context::deserialize(data);
}

void ShmProxy::mergeContext(Context& target, const Context& source) const {
    target.merge(source);
}

void ShmProxy::process(Context& ctx) {
    if (!mgr_.isRunning(filterName_)) {
        ctx.setError(filterName_, "process not running");
        return;
    }

    auto& shm = mgr_.getShmChannel(filterName_);
    auto serialized = serializeContext(ctx);
    shm.writeInput(serialized);

    auto& socket = mgr_.getSocket(filterName_);
    MessageStream ms(socket);
    ms.send({MessageType::EXEC, ++seq_, ""});

    Message reply;
    if (ms.tryReceive(reply, config_.timeout.count())) {
        if (reply.type == MessageType::DONE) {
            auto output = shm.readOutput();
            auto resultCtx = deserializeContext(output);
            mergeContext(ctx, resultCtx);
        } else {
            ctx.setError(filterName_,
                reply.payload.empty() ? "plugin error" : reply.payload);
        }
    } else {
        ctx.setError(filterName_, "timeout");
    }
}
