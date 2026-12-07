#pragma once

// The logos_sdk.h logos-module-builder generates for token_list_ui_backend, faked: the calls
// TokenListUiBackend makes, with the generated signatures (`nix build .#generate`).
// token_list_module names each call in `calls`; its async calls wait for the test to answer them
// (answerStatus(), answerRefresh()), and its other calls answer empty. intents_module records
// each respond and answers it, from the event loop or when the test releases it, with the next of
// the test's answers (taken, once they run out). The answers are posted to `events`, so those
// still pending when a test ends go with it rather than reach the next test's backend.

#include <QCoreApplication>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVariantMap>

#include <functional>
#include <string>

#include "logos_module_context.h"

struct Timeout {
    Timeout() = default;
    explicit Timeout(int ms) : ms(ms) {}
    int ms = 0;
};

namespace logos {
struct CallError {
    std::string code;
    std::string message;
    std::string origin;
    bool ok() const { return code.empty(); }
};
template <typename T>
struct AsyncResult {
    T value{};
    CallError error;
    bool ok() const { return error.ok(); }
};
} // namespace logos

struct LogosResult {
    bool success = false;
    QVariant value;
    QVariant error;
};

struct TokenListModule {
    QStringList calls;
    using Callback = std::function<void(logos::AsyncResult<QString>)>;
    QList<Callback> heldStatus, heldRefresh;
    static void answer(QList<Callback>& held, const QString& reply) {
        logos::AsyncResult<QString> r;
        r.value = reply;
        if (!held.isEmpty()) held.takeFirst()(r);
    }
    void answerStatus(const QString& reply) { answer(heldStatus, reply); }
    void answerRefresh(const QString& reply) { answer(heldRefresh, reply); }

    template <typename Cb, typename... A> void config_statusAsyncResult(Cb cb, A&&...) {
        calls << QStringLiteral("config_status");
        heldStatus.append(cb);
    }
    template <typename Cb, typename... A> void refresh_nowAsyncResult(Cb cb, A&&...) {
        calls << QStringLiteral("refresh_now");
        heldRefresh.append(cb);
    }
    template <typename... A> QString get_list_sources(A&&...) { calls << QStringLiteral("get_list_sources"); return {}; }
    template <typename... A> QString get_all_tokens(A&&...) { calls << QStringLiteral("get_all_tokens"); return {}; }
    template <typename... A> QString get_tokens(A&&...) { calls << QStringLiteral("get_tokens"); return {}; }
    template <typename... A> QString set_token_enabled(A&&...) { calls << QStringLiteral("set_token_enabled"); return {}; }
    template <typename... A> QString import_custom_tokens(A&&...) { calls << QStringLiteral("import_custom_tokens"); return {}; }
    template <typename... A> QString init_defaults(A&&...) { calls << QStringLiteral("init_defaults"); return {}; }
    template <typename... A> bool configure(A&&...) { calls << QStringLiteral("configure"); return false; }
    template <typename... A> bool add_custom_token(A&&...) { calls << QStringLiteral("add_custom_token"); return false; }
    template <typename... A> bool remove_custom_token(A&&...) { calls << QStringLiteral("remove_custom_token"); return false; }
};

struct Intents {
    // How intents_module answers a respond: it takes it, refuses it (it no longer holds the
    // delivery), or the call fails (no reply within its timeout).
    enum class Answer { Taken, Refused, CallFailed };
    struct Respond {
        QString module, dispatch;
        bool ok;
        QString dataJson, error;
    };

    QString module;
    QList<Answer>* answers = nullptr;
    QList<Respond>* responds = nullptr;
    QObject* events = nullptr;                     // the answers are posted here
    const bool* hold = nullptr;                    // ...or, while it is set, kept in held
    QList<std::function<void()>>* held = nullptr;

    void respondAsync(const QString& dispatch, bool ok, const QString& dataJson, const QString& error,
                      std::function<void(QString)> callback, Timeout = Timeout()) {
        const Answer a = next(dispatch, ok, dataJson, error);
        // The generated respondAsync hands a failed call over as an empty reply.
        const QString reply = a == Answer::Taken     ? QStringLiteral("{\"ok\":true}")
                            : a == Answer::Refused   ? QStringLiteral("{\"ok\":false}")
                                                     : QString();
        QMetaObject::invokeMethod(events, [callback, reply] { callback(reply); }, Qt::QueuedConnection);
    }
    void respondAsyncResult(const QString& dispatch, bool ok, const QString& dataJson, const QString& error,
                            std::function<void(logos::AsyncResult<QString>)> callback, Timeout = Timeout()) {
        const Answer a = next(dispatch, ok, dataJson, error);
        logos::AsyncResult<QString> r;
        if (a == Answer::CallFailed) r.error = {"call_failed", "timed out", module.toStdString()};
        else r.value = a == Answer::Taken ? QStringLiteral("{\"ok\":true}") : QStringLiteral("{\"ok\":false}");
        if (*hold) held->append([callback, r] { callback(r); });
        else QMetaObject::invokeMethod(events, [callback, r] { callback(r); }, Qt::QueuedConnection);
    }

private:
    Answer next(const QString& dispatch, bool ok, const QString& dataJson, const QString& error) {
        responds->append({module, dispatch, ok, dataJson, error});
        return answers->isEmpty() ? Answer::Taken : answers->takeFirst();
    }
};

struct LogosModules {
    TokenListModule token_list_module;
    QList<Intents::Answer> intentsAnswers;  // for the next responds, in order
    QList<Intents::Respond> responds;
    // While holdResponds, intents_module's replies to respondAsyncResult wait for releaseRespond(),
    // oldest first.
    bool holdResponds = false;
    QList<std::function<void()>> heldResponds;
    void releaseRespond() {
        if (!heldResponds.isEmpty()) heldResponds.takeFirst()();
    }

    QObject events;

    Intents bind_intents(const QString& moduleName) {
        return Intents{moduleName, &intentsAnswers, &responds, &events, &holdResponds, &heldResponds};
    }
};
