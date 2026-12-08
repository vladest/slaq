#include <gtk/gtk.h>
#include <webkit2/webkit2.h>
#include <jsc/jsc.h>
#include <libsoup/soup.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>

namespace {

struct LoginState {
    GtkWidget *window = nullptr;
    WebKitWebView *webView = nullptr;
    WebKitCookieManager *cookieManager = nullptr;
    guint pollTimerId = 0;
    bool finished = false;
    bool redirectedFromSsb = false;
    std::string initialDomain;
    std::string capturedToken;
    std::string capturedCookie;
    std::string capturedDomain;
};

std::string jsonEscape(const std::string &in)
{
    std::string out;
    out.reserve(in.size() + 8);
    for (unsigned char c : in) {
        switch (c) {
        case '"':  out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20) {
                char buf[8];
                std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                out += buf;
            } else {
                out.push_back(static_cast<char>(c));
            }
            break;
        }
    }
    return out;
}

bool isSlackHost(const std::string &uri)
{
    const std::string httpsPrefix = "https://";
    if (uri.rfind(httpsPrefix, 0) != 0) {
        return false;
    }
    const std::size_t hostStart = httpsPrefix.size();
    const std::size_t hostEnd = uri.find_first_of(":/?#", hostStart);
    std::string host = uri.substr(hostStart, hostEnd == std::string::npos ? std::string::npos : hostEnd - hostStart);
    for (char &ch : host) {
        if (ch >= 'A' && ch <= 'Z') {
            ch = static_cast<char>(ch - 'A' + 'a');
        }
    }
    if (host == "slack.com") {
        return true;
    }
    const std::string suffix = ".slack.com";
    return host.size() > suffix.size()
           && host.compare(host.size() - suffix.size(), suffix.size(), suffix) == 0;
}

void finishWithSuccess(LoginState *state)
{
    if (state->finished) {
        return;
    }
    state->finished = true;
    if (state->pollTimerId != 0) {
        g_source_remove(state->pollTimerId);
        state->pollTimerId = 0;
    }
    const std::string domain = state->capturedDomain.empty() ? state->initialDomain : state->capturedDomain;
    std::cout << "{\"ok\":true,\"token\":\"" << jsonEscape(state->capturedToken)
              << "\",\"cookie\":\"" << jsonEscape(state->capturedCookie)
              << "\",\"domain\":\"" << jsonEscape(domain) << "\"}\n" << std::flush;
    gtk_main_quit();
}

void finishWithoutSession(LoginState *state, bool useBrowserOAuth)
{
    if (state->finished) {
        return;
    }
    state->finished = true;
    if (state->pollTimerId != 0) {
        g_source_remove(state->pollTimerId);
        state->pollTimerId = 0;
    }
    std::cout << (useBrowserOAuth ? R"({"browserOAuth":true})" : R"({"cancelled":true})")
              << '\n' << std::flush;
    gtk_main_quit();
}

void onCookiesReady(GObject *sourceObject, GAsyncResult *res, gpointer userData)
{
    auto *state = static_cast<LoginState *>(userData);
    if (state->finished) {
        return;
    }
    GError *error = nullptr;
    GList *cookies = webkit_cookie_manager_get_cookies_finish(WEBKIT_COOKIE_MANAGER(sourceObject), res, &error);
    if (error != nullptr) {
        g_error_free(error);
        return;
    }

    for (GList *l = cookies; l != nullptr; l = l->next) {
        auto *cookie = static_cast<SoupCookie *>(l->data);
        const char *name = soup_cookie_get_name(cookie);
        const char *value = soup_cookie_get_value(cookie);
        if (name != nullptr && std::strcmp(name, "d") == 0 && value != nullptr && value[0] != '\0') {
            state->capturedCookie = value;
            break;
        }
    }
    g_list_free_full(cookies, reinterpret_cast<GDestroyNotify>(soup_cookie_free));

    if (!state->capturedToken.empty() && !state->capturedCookie.empty()) {
        finishWithSuccess(state);
    } else if (!state->capturedCookie.empty() && state->capturedToken.empty() && !state->redirectedFromSsb) {
        const char *uri = webkit_web_view_get_uri(state->webView);
        if (uri != nullptr) {
            std::string uriStr(uri);
            if (uriStr.find("/ssb/redirect") != std::string::npos
                || uriStr.find("/ssb/signin_redirect") != std::string::npos) {
                state->redirectedFromSsb = true;
                webkit_web_view_load_uri(state->webView, "https://app.slack.com/client");
            }
        }
    }
}

void onJsEvaluated(GObject *sourceObject, GAsyncResult *res, gpointer userData)
{
    auto *state = static_cast<LoginState *>(userData);
    if (state->finished) {
        return;
    }
    GError *error = nullptr;
    JSCValue *val = webkit_web_view_evaluate_javascript_finish(WEBKIT_WEB_VIEW(sourceObject), res, &error);
    if (error != nullptr) {
        g_error_free(error);
        return;
    }
    if (val != nullptr && jsc_value_is_string(val)) {
        char *raw = jsc_value_to_string(val);
        if (raw != nullptr) {
            std::string payload(raw);
            g_free(raw);
            // Format: "<token>\n<domain>"
            const std::size_t sep = payload.find('\n');
            const std::string tok = (sep == std::string::npos) ? payload : payload.substr(0, sep);
            const std::string dom = (sep == std::string::npos) ? std::string() : payload.substr(sep + 1);
            if (tok.rfind("xoxc-", 0) == 0 && tok.size() > 20) {
                state->capturedToken = tok;
            }
            if (!dom.empty()) {
                state->capturedDomain = dom;
            }
        }
    }
    if (val != nullptr) {
        g_object_unref(val);
    }

    if (!state->capturedToken.empty() && !state->capturedCookie.empty()) {
        finishWithSuccess(state);
    } else {
        webkit_cookie_manager_get_cookies(state->cookieManager,
                                          "https://app.slack.com",
                                          nullptr,
                                          onCookiesReady,
                                          state);
    }
}

void probeCredentials(LoginState *state)
{
    if (state->finished || state->webView == nullptr) {
        return;
    }
    const char *uri = webkit_web_view_get_uri(state->webView);
    if (uri == nullptr || !isSlackHost(uri)) {
        return;
    }

    static const char *kExtractScript = R"JS(
(() => {
  try {
    let token = "";
    let domain = "";
    const cfgRaw = window.localStorage ? window.localStorage.getItem("localConfig_v2") : null;
    if (cfgRaw) {
      try {
        const cfg = JSON.parse(cfgRaw);
        const teams = cfg && cfg.teams ? Object.values(cfg.teams) : [];
        const activeId = cfg && cfg.lastActiveTeamId;
        let chosen = teams.find(t => t && t.id === activeId && t.token && t.token.startsWith("xoxc-"));
        if (!chosen) {
          chosen = teams.find(t => t && t.token && t.token.startsWith("xoxc-"));
        }
        if (chosen) {
          token = chosen.token || "";
          domain = chosen.domain || chosen.url || "";
        }
      } catch (e) {}
    }
    if (!token && window.localStorage) {
      const joined = Object.values(window.localStorage).join("\n");
      const m = joined.match(/xoxc-[a-zA-Z0-9-]+/);
      if (m) token = m[0];
    }
    if (!token && window.boot_data && typeof window.boot_data.api_token === "string") {
      token = window.boot_data.api_token;
    }
    if (!domain && window.location && window.location.hostname && window.location.hostname.endsWith(".slack.com")
        && window.location.hostname !== "app.slack.com") {
      domain = window.location.hostname;
    }
    return token + "\n" + domain;
  } catch (e) {
    return "\n";
  }
})()
)JS";

    webkit_web_view_evaluate_javascript(state->webView,
                                        kExtractScript,
                                        -1,
                                        nullptr,
                                        nullptr,
                                        nullptr,
                                        onJsEvaluated,
                                        state);
}

gboolean onPollTimer(gpointer userData)
{
    auto *state = static_cast<LoginState *>(userData);
    if (state->finished) {
        return G_SOURCE_REMOVE;
    }
    probeCredentials(state);
    return G_SOURCE_CONTINUE;
}

void onLoadChanged(WebKitWebView * /*webView*/, WebKitLoadEvent loadEvent, gpointer userData)
{
    auto *state = static_cast<LoginState *>(userData);
    if (loadEvent == WEBKIT_LOAD_COMMITTED || loadEvent == WEBKIT_LOAD_FINISHED) {
        probeCredentials(state);
    }
}

gboolean onDecidePolicy(WebKitWebView *webView,
                        WebKitPolicyDecision *decision,
                        WebKitPolicyDecisionType decisionType,
                        gpointer userData)
{
    auto *state = static_cast<LoginState *>(userData);
    if (decisionType == WEBKIT_POLICY_DECISION_TYPE_NAVIGATION_ACTION
        || decisionType == WEBKIT_POLICY_DECISION_TYPE_NEW_WINDOW_ACTION) {
        auto *navDecision = WEBKIT_NAVIGATION_POLICY_DECISION(decision);
        WebKitNavigationAction *action = webkit_navigation_policy_decision_get_navigation_action(navDecision);
        WebKitURIRequest *request = webkit_navigation_action_get_request(action);
        const char *uri = request ? webkit_uri_request_get_uri(request) : nullptr;
        if (uri != nullptr) {
            std::string uriStr(uri);
            if (uriStr.rfind("slack://", 0) == 0) {
                // Prevent launching external Slack desktop app; open web client inside our login view instead
                webkit_policy_decision_ignore(decision);
                if (!state->redirectedFromSsb) {
                    state->redirectedFromSsb = true;
                    webkit_web_view_load_uri(webView, "https://app.slack.com/client");
                }
                return TRUE;
            }
        }
    }
    return FALSE;
}

void onPopupClose(WebKitWebView * /*popupView*/, gpointer popupWindow)
{
    gtk_widget_destroy(GTK_WIDGET(popupWindow));
}

GtkWidget *onCreatePopup(WebKitWebView *webView,
                         WebKitNavigationAction * /*action*/,
                         gpointer /*userData*/)
{
    GtkWidget *popupWin = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(popupWin), "Sign in");
    gtk_window_set_default_size(GTK_WINDOW(popupWin), 560, 680);
    gtk_window_set_position(GTK_WINDOW(popupWin), GTK_WIN_POS_CENTER);

    GtkWidget *popupWebView = webkit_web_view_new_with_related_view(webView);
    gtk_container_add(GTK_CONTAINER(popupWin), popupWebView);
    g_signal_connect(popupWebView, "close", G_CALLBACK(onPopupClose), popupWin);
    gtk_widget_show_all(popupWin);
    return popupWebView;
}

gboolean onWindowDelete(GtkWidget * /*widget*/, GdkEvent * /*event*/, gpointer userData)
{
    auto *state = static_cast<LoginState *>(userData);
    finishWithoutSession(state, false);
    return FALSE;
}

bool isValidYoutubeId(const std::string &id)
{
    if (id.size() != 11) {
        return false;
    }
    for (unsigned char ch : id) {
        const bool ok = (ch >= 'a' && ch <= 'z')
                        || (ch >= 'A' && ch <= 'Z')
                        || (ch >= '0' && ch <= '9')
                        || ch == '-' || ch == '_';
        if (!ok) {
            return false;
        }
    }
    return true;
}

GtkWidget *onYoutubeCreateExternal(WebKitWebView * /*webView*/,
                                   WebKitNavigationAction *navigationAction,
                                   gpointer userData)
{
    GtkWidget *win = static_cast<GtkWidget *>(userData);
    WebKitURIRequest *req = webkit_navigation_action_get_request(navigationAction);
    if (req != nullptr) {
        const char *uri = webkit_uri_request_get_uri(req);
        if (uri != nullptr && (std::strncmp(uri, "https://", 8) == 0 || std::strncmp(uri, "http://", 7) == 0)) {
            gtk_show_uri_on_window(GTK_WINDOW(win), uri, GDK_CURRENT_TIME, nullptr);
        }
    }
    return nullptr;
}

gboolean onYoutubeWindowDelete(GtkWidget * /*widget*/, GdkEvent * /*event*/, gpointer /*userData*/)
{
    gtk_main_quit();
    return FALSE;
}

int runYoutubePlayer(const std::string &videoId, const std::string &title)
{
    if (!isValidYoutubeId(videoId)) {
        std::cerr << "Invalid YouTube video ID\n";
        return 1;
    }

    WebKitWebContext *context = webkit_web_context_new_ephemeral();
    WebKitSettings *settings = webkit_settings_new();
    webkit_settings_set_enable_javascript(settings, TRUE);
    webkit_settings_set_enable_fullscreen(settings, TRUE);
    webkit_settings_set_enable_html5_local_storage(settings, TRUE);
    webkit_settings_set_media_playback_requires_user_gesture(settings, FALSE);

    GtkWidget *webViewWidget = GTK_WIDGET(g_object_new(
        WEBKIT_TYPE_WEB_VIEW,
        "web-context", context,
        "settings", settings,
        nullptr));
    g_object_unref(settings);
    g_object_unref(context);

    WebKitWebView *webView = WEBKIT_WEB_VIEW(webViewWidget);
    GdkRGBA bg = { 0.0, 0.0, 0.0, 1.0 };
    webkit_web_view_set_background_color(webView, &bg);

    GtkWidget *window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    const std::string windowTitle = title.empty()
                                        ? "YouTube — Slaq"
                                        : (title + " — YouTube (Slaq)");
    gtk_window_set_title(GTK_WINDOW(window), windowTitle.c_str());
    gtk_window_set_default_size(GTK_WINDOW(window), 854, 480);
    gtk_window_set_position(GTK_WINDOW(window), GTK_WIN_POS_CENTER);
    gtk_container_add(GTK_CONTAINER(window), webViewWidget);

    g_signal_connect(window, "delete-event", G_CALLBACK(onYoutubeWindowDelete), nullptr);
    g_signal_connect(webView, "create", G_CALLBACK(onYoutubeCreateExternal), window);

    // Load YouTube's embed endpoint directly with an explicit third-party HTTPS Referer
    // header (matching Slack's own embed origin) to avoid YouTube Error 152-4 / 153.
    const std::string embedUrl =
        "https://www.youtube.com/embed/" + videoId + "?autoplay=1&rel=0";
    WebKitURIRequest *request = webkit_uri_request_new(embedUrl.c_str());
    if (SoupMessageHeaders *headers = webkit_uri_request_get_http_headers(request)) {
        soup_message_headers_replace(headers, "Referer", "https://app.slack.com/");
    }

    gtk_widget_show_all(window);
    webkit_web_view_load_request(webView, request);
    g_object_unref(request);

    gtk_main();
    return 0;
}

} // namespace

int main(int argc, char *argv[])
{
    gtk_init(&argc, &argv);

    if (argc >= 3 && argv[1] != nullptr && std::strcmp(argv[1], "--youtube") == 0) {
        const std::string videoId = argv[2] != nullptr ? argv[2] : "";
        std::string title;
        if (argc >= 5 && argv[3] != nullptr && std::strcmp(argv[3], "--title") == 0 && argv[4] != nullptr) {
            title = argv[4];
        }
        return runYoutubePlayer(videoId, title);
    }

    std::string targetUrl = "https://slack.com/signin";
    std::string initialDomain;
    if (argc >= 2 && argv[1] != nullptr && argv[1][0] != '\0') {
        const std::string candidate(argv[1]);
        if (isSlackHost(candidate)) {
            targetUrl = candidate;
        }
    }
    if (argc >= 3 && argv[2] != nullptr) {
        initialDomain = argv[2];
    }

    LoginState state;
    state.initialDomain = initialDomain;

    WebKitWebContext *context = webkit_web_context_new_ephemeral();
    state.cookieManager = webkit_web_context_get_cookie_manager(context);

    WebKitSettings *settings = webkit_settings_new();
    webkit_settings_set_enable_javascript(settings, TRUE);
    webkit_settings_set_javascript_can_open_windows_automatically(settings, TRUE);
    webkit_settings_set_enable_html5_local_storage(settings, TRUE);
    webkit_settings_set_enable_html5_database(settings, TRUE);
    GtkWidget *webViewWidget = GTK_WIDGET(g_object_new(
        WEBKIT_TYPE_WEB_VIEW,
        "web-context", context,
        "settings", settings,
        nullptr));
    g_object_unref(settings);
    g_object_unref(context);

    state.webView = WEBKIT_WEB_VIEW(webViewWidget);

    GtkWidget *window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    state.window = window;
    gtk_window_set_title(GTK_WINDOW(window), "Sign in to Slack — Slaq");
    gtk_window_set_default_size(GTK_WINDOW(window), 1024, 760);
    gtk_window_set_position(GTK_WINDOW(window), GTK_WIN_POS_CENTER);

    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    GtkWidget *infoBar = gtk_info_bar_new();
    gtk_info_bar_set_message_type(GTK_INFO_BAR(infoBar), GTK_MESSAGE_INFO);
    gtk_info_bar_add_button(GTK_INFO_BAR(infoBar), "Use browser OAuth", GTK_RESPONSE_APPLY);
    g_signal_connect(infoBar, "response", G_CALLBACK(+[](GtkInfoBar *, gint response, gpointer data) {
        if (response == GTK_RESPONSE_APPLY)
            finishWithoutSession(static_cast<LoginState *>(data), true);
    }), &state);
    GtkWidget *infoLabel = gtk_label_new(
        "Sign in below. If Slack or your identity provider rejects this browser, use browser OAuth.");
    gtk_label_set_line_wrap(GTK_LABEL(infoLabel), TRUE);
    gtk_container_add(GTK_CONTAINER(gtk_info_bar_get_content_area(GTK_INFO_BAR(infoBar))), infoLabel);
    gtk_box_pack_start(GTK_BOX(vbox), infoBar, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vbox), webViewWidget, TRUE, TRUE, 0);
    gtk_container_add(GTK_CONTAINER(window), vbox);

    g_signal_connect(window, "delete-event", G_CALLBACK(onWindowDelete), &state);
    g_signal_connect(state.webView, "load-changed", G_CALLBACK(onLoadChanged), &state);
    g_signal_connect(state.webView, "decide-policy", G_CALLBACK(onDecidePolicy), &state);
    g_signal_connect(state.webView, "create", G_CALLBACK(onCreatePopup), &state);

    state.pollTimerId = g_timeout_add(600, onPollTimer, &state);

    gtk_widget_show_all(window);
    webkit_web_view_load_uri(state.webView, targetUrl.c_str());

    gtk_main();
    return 0;
}
