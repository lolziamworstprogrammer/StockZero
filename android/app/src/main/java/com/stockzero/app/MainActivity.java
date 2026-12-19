package com.stockzero.app;

import android.app.Activity;
import android.os.Bundle;
import android.webkit.JavascriptInterface;
import android.webkit.WebChromeClient;
import android.webkit.WebView;
import android.webkit.WebViewClient;

import org.json.JSONObject;

import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

public class MainActivity extends Activity {
    private final ExecutorService worker = Executors.newSingleThreadExecutor();
    private final Object engineLock = new Object();
    private WebView webView;
    private volatile boolean destroyed = false;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        webView = new WebView(this);
        webView.getSettings().setJavaScriptEnabled(true);
        webView.getSettings().setDomStorageEnabled(true);
        webView.setWebChromeClient(new WebChromeClient());
        webView.setWebViewClient(new WebViewClient());
        webView.addJavascriptInterface(new StockZeroBridge(), "StockZero");
        setContentView(webView);
        webView.loadUrl("file:///android_asset/index.html");

        worker.execute(() -> {
            boolean ready = false;
            try {
                File net = new File(getFilesDir(), "nn-baff1ede1f90.nnue");
                if (!net.exists() || net.length() == 0) {
                    try (InputStream in = getAssets().open("nn-baff1ede1f90.nnue");
                         OutputStream out = new FileOutputStream(net)) {
                        byte[] buffer = new byte[16384];
                        int count;
                        while ((count = in.read(buffer)) != -1) out.write(buffer, 0, count);
                    }
                }
                synchronized (engineLock) {
                    ready = NativeEngine.nativeInit(net.getAbsolutePath());
                }
            } catch (Exception e) {
                final String error = e.getMessage() == null ? "unknown error" : e.getMessage();
                runOnUiThread(() -> callJs("onEngineError", error));
                return;
            }
            final boolean result = ready;
            runOnUiThread(() -> {
                if (!destroyed) webView.evaluateJavascript("onEngineReady(" + result + ")", null);
            });
        });
    }

    private void callJs(String function, String value) {
        if (destroyed || webView == null) return;
        webView.evaluateJavascript(function + "(" + JSONObject.quote(value == null ? "" : value) + ")", null);
    }

    private final class StockZeroBridge {
        @JavascriptInterface
        public String getState() {
            synchronized (engineLock) {
                return NativeEngine.nativeGetState();
            }
        }

        @JavascriptInterface
        public boolean playMove(String move) {
            synchronized (engineLock) {
                return NativeEngine.nativePlayMove(move);
            }
        }

        @JavascriptInterface
        public void engineMove(int depth, int hardTimeMs) {
            worker.execute(() -> {
                try {
                    String move;
                    synchronized (engineLock) {
                        move = NativeEngine.nativeEngineMove(depth, hardTimeMs);
                    }
                    final String result = move == null ? "" : move;
                    runOnUiThread(() -> callJs("onEngineMove", result));
                } catch (Exception e) {
                    final String error = e.getMessage() == null ? "unknown error" : e.getMessage();
                    runOnUiThread(() -> callJs("onEngineError", error));
                }
            });
        }

        @JavascriptInterface
        public void newGame() {
            synchronized (engineLock) {
                NativeEngine.nativeNewGame();
            }
        }
    }

    @Override
    public void onBackPressed() {
        if (webView != null && webView.canGoBack()) webView.goBack();
        else super.onBackPressed();
    }

    @Override
    protected void onDestroy() {
        destroyed = true;
        worker.shutdownNow();
        if (webView != null) {
            webView.removeJavascriptInterface("StockZero");
            webView.destroy();
            webView = null;
        }
        super.onDestroy();
    }
}
