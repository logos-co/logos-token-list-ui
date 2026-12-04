#pragma once

#include "logos_module_context.h"
#include "rep_TokenListsRequester_source.h"

#include <QString>

// Asks intents_module for evm.token_lists.configure on a click in its view, as
// a wallet does, and shows how the newest request ended.
class TokenListsRequesterBackend : public TokenListsRequesterSimpleSource,
                                   public LogosModuleContext {
    Q_OBJECT
public:
    explicit TokenListsRequesterBackend(QObject* parent = nullptr)
        : TokenListsRequesterSimpleSource(parent) {}

    void ask() override;

protected:
    void onContextReady() override;

private:
    void fetchResult(const QString& handle);
    void setOutcome(const QString& outcome);

    int m_number = 0;
    QString m_handle;
    QString m_receipt;
};
