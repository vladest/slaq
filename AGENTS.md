Use lower camel case for C++ object instances exposed to QML, including application singletons and context properties (for example, `slackClient` and `navigationState`). Use upper camel case for registered QML type names.

Keep backend logic, event handling, and persistence in C++. Use QML for presentation and small UI bindings.

QML Connections must target objects on the QML engine thread. Forward worker notifications to a GUI-thread QObject using a queued method invocation or a C++ queued connection.
