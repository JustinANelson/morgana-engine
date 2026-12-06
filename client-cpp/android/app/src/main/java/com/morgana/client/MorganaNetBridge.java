package com.morgana.client;

import java.util.concurrent.TimeUnit;
import okhttp3.OkHttpClient;
import okhttp3.Request;
import okhttp3.Response;
import okhttp3.WebSocket;
import okhttp3.WebSocketListener;

public final class MorganaNetBridge {
    private static final OkHttpClient CLIENT = new OkHttpClient.Builder()
            .connectTimeout(15, TimeUnit.SECONDS)
            .readTimeout(0, TimeUnit.SECONDS)
            .build();

    private static WebSocket activeWs;

    private static native void onNativeOpen(long ptr);
    private static native void onNativeMessage(long ptr, String msg);
    private static native void onNativeClose(long ptr, String reason);

    public static synchronized boolean wsConnect(final long nativePtr, final String url) {
        wsClose();
        try {
            Request req = new Request.Builder().url(url).build();
            activeWs = CLIENT.newWebSocket(req, new WebSocketListener() {
                @Override
                public void onOpen(WebSocket webSocket, Response response) {
                    onNativeOpen(nativePtr);
                }

                @Override
                public void onMessage(WebSocket webSocket, String text) {
                    onNativeMessage(nativePtr, text);
                }

                @Override
                public void onClosing(WebSocket webSocket, int code, String reason) {
                    webSocket.close(1000, null);
                    onNativeClose(nativePtr, reason != null ? reason : "closed");
                }

                @Override
                public void onFailure(WebSocket webSocket, Throwable t, Response response) {
                    onNativeClose(nativePtr, t.getMessage() != null ? t.getMessage() : "connection failed");
                }
            });
            return true;
        } catch (Throwable t) {
            return false;
        }
    }

    public static synchronized boolean wsSendText(final String text) {
        return activeWs != null && activeWs.send(text);
    }

    public static synchronized void wsClose() {
        if (activeWs != null) {
            try {
                activeWs.close(1000, "disconnect");
            } catch (Throwable ignored) {}
            activeWs = null;
        }
    }

    public static byte[] httpGet(final String url) {
        Request req = new Request.Builder().url(url).build();
        try (Response resp = CLIENT.newCall(req).execute()) {
            if (!resp.isSuccessful() || resp.body() == null) return null;
            return resp.body().bytes();
        } catch (Throwable t) {
            return null;
        }
    }
}
