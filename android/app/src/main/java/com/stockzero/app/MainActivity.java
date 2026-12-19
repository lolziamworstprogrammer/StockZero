package com.stockzero.app;

import android.app.Activity;
import android.os.Bundle;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Color;
import android.view.MotionEvent;
import android.view.View;
import android.view.Gravity;
import android.widget.*;
import android.content.Context;
import java.io.*;
import java.util.*;
import java.util.concurrent.*;

public class MainActivity extends Activity {
    private final ExecutorService worker = Executors.newSingleThreadExecutor();
    private ChessBoardView boardView;
    private TextView status;
    private Spinner difficulty;
    private EditText customDepth;
    private String board = "";
    private String side = "w";
    private String legal = "";
    private boolean terminal = false;
    private int selected = -1;
    private boolean busy = true;
    private int customDepthValue = 8;

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        buildUi();
        status.setText("Loading StockZero NNUE...");
        worker.execute(() -> {
            boolean loaded = false;
            try {
                File net = new File(getFilesDir(), "nn-baff1ede1f90.nnue");
                if (!net.exists()) {
                    try (InputStream in = getAssets().open("nn-baff1ede1f90.nnue");
                         OutputStream out = new FileOutputStream(net)) {
                        byte[] buffer = new byte[8192]; int n;
                        while ((n = in.read(buffer)) > 0) out.write(buffer, 0, n);
                    }
                }
                loaded = NativeEngine.nativeInit(net.getAbsolutePath());
                final boolean ok = loaded;
                runOnUiThread(() -> {
                    if (ok) refreshBoard("StockZero ready. Your move.");
                    else status.setText("Engine initialized, but NNUE failed to load.");
                });
            } catch (Exception e) {
                runOnUiThread(() -> status.setText("Engine setup failed: " + e.getMessage()));
            }
        });
    }

    private void buildUi() {
        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setPadding(12, 12, 12, 12);
        root.setBackgroundColor(Color.rgb(24, 27, 32));

        TextView title = new TextView(this);
        title.setText("STOCKZERO");
        title.setTextColor(Color.WHITE);
        title.setTextSize(24);
        title.setGravity(Gravity.CENTER);
        title.setPadding(0, 4, 0, 8);
        root.addView(title, new LinearLayout.LayoutParams(-1, -2));

        status = new TextView(this);
        status.setTextColor(Color.LTGRAY);
        status.setTextSize(14);
        status.setGravity(Gravity.CENTER);
        status.setPadding(0, 4, 0, 10);
        root.addView(status, new LinearLayout.LayoutParams(-1, -2));

        boardView = new ChessBoardView(this);
        root.addView(boardView, new LinearLayout.LayoutParams(-1, 0, 1f));

        LinearLayout controls = new LinearLayout(this);
        controls.setGravity(Gravity.CENTER_VERTICAL);
        difficulty = new Spinner(this);
        String[] levels = {"Easy (depth 1)", "Normal (depth 3)", "Hard (dynamic)", "Custom depth"};
        ArrayAdapter<String> adapter = new ArrayAdapter<>(this, android.R.layout.simple_spinner_dropdown_item, levels);
        difficulty.setAdapter(adapter);
        controls.addView(difficulty, new LinearLayout.LayoutParams(0, 48, 1f));

        customDepth = new EditText(this);
        customDepth.setSingleLine(true);
        customDepth.setText("8");
        customDepth.setHint("Depth");
        customDepth.setInputType(2);
        customDepth.setTextColor(Color.WHITE);
        customDepth.setHintTextColor(Color.GRAY);
        customDepth.setSelectAllOnFocus(true);
        customDepth.setVisibility(View.GONE);
        controls.addView(customDepth, new LinearLayout.LayoutParams(72, 48));
        difficulty.setOnItemSelectedListener(new android.widget.AdapterView.OnItemSelectedListener() {
            public void onItemSelected(android.widget.AdapterView<?> p, View v, int position, long id) {
                customDepth.setVisibility(position == 3 ? View.VISIBLE : View.GONE);
            }
            public void onNothingSelected(android.widget.AdapterView<?> p) {}
        });
        root.addView(controls);

        Button newGame = new Button(this);
        newGame.setText("New game");
        newGame.setOnClickListener(v -> {
            if (busy) return;
            busy = true; selected = -1;
            worker.execute(() -> {
                NativeEngine.nativeNewGame();
                runOnUiThread(() -> { busy = false; refreshBoard("New game. Your move."); });
            });
        });
        root.addView(newGame, new LinearLayout.LayoutParams(-1, -2));
        setContentView(root);
    }

    private void refreshBoard(String message) {
        String state = NativeEngine.nativeGetState();
        String[] parts = state.split("\\|", -1);
        if (parts.length < 6) { status.setText("Could not read engine position."); return; }
        board = parts[0]; side = parts[1]; terminal = parts[3].equals("1"); legal = parts[5];
        selected = -1;
        boardView.invalidate();
        if (terminal) status.setText(parts[4].equals("mate") ? (side.equals("w") ? "Checkmate. StockZero wins." : "Checkmate. You win!") :
                parts[4].equals("stalemate") ? "Draw by stalemate." : "Draw.");
        else status.setText(message);
    }

    private void onSquareTap(int square) {
        if (busy || terminal || board.length() != 64 || !side.equals("w")) return;
        if (selected < 0) {
            if (isWhitePiece(board.charAt(square))) { selected = square; boardView.invalidate(); }
            return;
        }
        if (selected == square) { selected = -1; boardView.invalidate(); return; }
        String from = toUci(selected), to = toUci(square);
        String chosen = null;
        for (String move : legal.split(",")) {
            if (move.length() >= 4 && move.substring(0, 2).equals(from) && move.substring(2, 4).equals(to)) {
                if (move.length() == 4 || move.endsWith("q")) { chosen = move; break; }
                if (chosen == null) chosen = move;
            }
        }
        if (chosen == null) {
            if (isWhitePiece(board.charAt(square))) selected = square;
            else selected = -1;
            boardView.invalidate(); return;
        }
        final String playerMove = chosen;
        busy = true; selected = -1; boardView.invalidate();
        if (!NativeEngine.nativePlayMove(playerMove)) { busy = false; refreshBoard("Illegal move."); return; }
        refreshBoard("StockZero is thinking...");
        busy = true;
        int level = difficulty.getSelectedItemPosition();
        int depth = level == 0 ? 1 : level == 1 ? 3 : 0;
        int time = level == 2 ? 12000 : 8000;
        if (level == 3) {
            try { depth = Math.max(1, Math.min(30, Integer.parseInt(customDepth.getText().toString()))); }
            catch (Exception ignored) { depth = customDepthValue; }
        }
        final int searchDepth = depth, searchTime = time;
        worker.execute(() -> {
            String reply = NativeEngine.nativeEngineMove(searchDepth, searchTime);
            final String result = reply;
            runOnUiThread(() -> {
                busy = false;
                refreshBoard(result.isEmpty() ? "Game over." : "StockZero played " + result + ".");
            });
        });
    }

    private boolean isWhitePiece(char c) { return c >= 'A' && c <= 'Z'; }
    private String toUci(int square) {
        int file = square % 8, rank = 7 - square / 8;
        return "" + (char)('a' + file) + (char)('1' + rank);
    }

    @Override protected void onDestroy() {
        super.onDestroy();
        worker.shutdownNow();
    }

    private final class ChessBoardView extends View {
        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final String glyphs = ".♙♘♗♖♕♔..♟♞♝♜♛♚";
        ChessBoardView(Context context) { super(context); setLayerType(View.LAYER_TYPE_SOFTWARE, null); }
        @Override protected void onMeasure(int widthSpec, int heightSpec) {
            int w = MeasureSpec.getSize(widthSpec);
            int h = MeasureSpec.getSize(heightSpec);
            int size = Math.min(w, h > 0 ? h : w);
            setMeasuredDimension(size, size);
        }
        @Override protected void onDraw(Canvas canvas) {
            super.onDraw(canvas);
            float cell = getWidth() / 8f;
            for (int r = 0; r < 8; r++) for (int f = 0; f < 8; f++) {
                int index = r * 8 + f;
                boolean light = ((r + f) & 1) == 0;
                paint.setColor(index == selected ? Color.rgb(246, 214, 90) : light ? Color.rgb(238, 238, 210) : Color.rgb(118, 150, 86));
                canvas.drawRect(f * cell, r * cell, (f + 1) * cell, (r + 1) * cell, paint);
                if (board.length() == 64) {
                    char piece = board.charAt(index);
                    if (piece != '.') {
                        paint.setTextAlign(Paint.Align.CENTER);
                        paint.setTextSize(cell * 0.72f);
                        paint.setColor(isWhitePiece(piece) ? Color.WHITE : Color.rgb(28, 30, 34));
                        paint.setShadowLayer(1.5f, 0, 1, isWhitePiece(piece) ? Color.DKGRAY : Color.LTGRAY);
                        canvas.drawText(pieceGlyph(piece), (f + .5f) * cell, (r + .75f) * cell, paint);
                        paint.clearShadowLayer();
                    }
                }
            }
            if (selected >= 0 && !legal.isEmpty()) {
                String from = toUci(selected);
                for (String move : legal.split(",")) if (move.startsWith(from) && move.length() >= 4) {
                    int file = move.charAt(2) - 'a', rank = move.charAt(3) - '1';
                    float cx = (file + .5f) * cell, cy = (7 - rank + .5f) * cell;
                    paint.setColor(Color.argb(110, 25, 25, 25));
                    canvas.drawCircle(cx, cy, cell * .13f, paint);
                }
            }
        }
        private String pieceGlyph(char p) {
            switch (p) {
                case 'P': return "♙"; case 'N': return "♘"; case 'B': return "♗"; case 'R': return "♖"; case 'Q': return "♕"; case 'K': return "♔";
                case 'p': return "♟"; case 'n': return "♞"; case 'b': return "♝"; case 'r': return "♜"; case 'q': return "♛"; case 'k': return "♚";
                default: return "";
            }
        }
        @Override public boolean onTouchEvent(MotionEvent event) {
            if (event.getAction() == MotionEvent.ACTION_UP) {
                float cell = getWidth() / 8f;
                int file = Math.max(0, Math.min(7, (int)(event.getX() / cell)));
                int rank = Math.max(0, Math.min(7, (int)(event.getY() / cell)));
                onSquareTap(rank * 8 + file);
                return true;
            }
            return true;
        }
    }
}
