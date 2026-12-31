package com.mixpilot.remote;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Context;
import android.content.pm.ActivityInfo;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.os.Bundle;
import android.text.InputType;
import android.view.Gravity;
import android.view.View;
import android.widget.Button;
import android.widget.CheckBox;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.SeekBar;
import android.widget.ScrollView;
import android.widget.TextView;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.io.BufferedReader;
import java.io.BufferedWriter;
import java.io.IOException;
import java.io.InputStreamReader;
import java.io.OutputStreamWriter;
import java.net.InetSocketAddress;
import java.net.Socket;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.ScheduledExecutorService;
import java.util.concurrent.TimeUnit;

public final class MainActivity extends Activity {
    private static final int BG = Color.rgb(242, 244, 247);
    private static final int CARD = Color.WHITE;
    private static final int TEXT = Color.rgb(34, 39, 45);
    private static final int MUTED = Color.rgb(105, 113, 123);
    private static final int LINE = Color.rgb(219, 224, 230);

    private final ExecutorService io = Executors.newSingleThreadExecutor();
    private final ExecutorService sendIo = Executors.newSingleThreadExecutor();
    private final ScheduledExecutorService heartbeat = Executors.newSingleThreadScheduledExecutor();
    private final List<ChannelStrip> strips = new ArrayList<>();
    private Socket socket;
    private BufferedWriter writer;
    private String host = "";
    private String pairCode = "";
    private volatile boolean connected = false;
    private volatile boolean connecting = false;
    private volatile boolean manualDisconnect = false;
    private boolean applyingState = false;

    private EditText hostInput;
    private EditText codeInput;
    private Button connectButton;
    private TextView statusText;
    private LinearLayout channelArea;
    private SeekBar mixMaster;
    private SeekBar hpMaster;
    private TextView mixMasterValue;
    private TextView hpMasterValue;
    private CheckBox mixMasterMute;
    private CheckBox hpMasterMute;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        setRequestedOrientation(ActivityInfo.SCREEN_ORIENTATION_LANDSCAPE);
        buildUi();
        hostInput.setText(getPreferences(Context.MODE_PRIVATE).getString("host", ""));
        // Keep the LAN session active and detect a broken Wi-Fi path quickly.
        heartbeat.scheduleAtFixedRate(() -> {
            if (connected) sendCommand(json("get_state"));
        }, 4, 5, TimeUnit.SECONDS);
    }

    private void buildUi() {
        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setPadding(dp(10), dp(8), dp(10), dp(8));
        root.setBackgroundColor(BG);

        LinearLayout header = new LinearLayout(this);
        header.setGravity(Gravity.CENTER_VERTICAL);
        header.setPadding(dp(10), dp(5), dp(10), dp(5));
        header.setBackground(cardBackground(CARD, LINE, 8));
        root.addView(header, new LinearLayout.LayoutParams(-1, dp(58)));

        TextView title = text("MixPilot", 21, TEXT, true);
        header.addView(title, new LinearLayout.LayoutParams(dp(112), -2));
        statusText = text("Not connected", 11, MUTED, false);
        header.addView(statusText, new LinearLayout.LayoutParams(0, -2, 1f));

        hostInput = new EditText(this);
        hostInput.setSingleLine(true);
        hostInput.setHint("PC IP address");
        hostInput.setTextSize(12);
        hostInput.setPadding(dp(8), 0, dp(8), 0);
        header.addView(hostInput, new LinearLayout.LayoutParams(dp(146), dp(38)));

        codeInput = new EditText(this);
        codeInput.setSingleLine(true);
        codeInput.setHint("Pair code");
        codeInput.setInputType(InputType.TYPE_CLASS_NUMBER | InputType.TYPE_NUMBER_VARIATION_PASSWORD);
        codeInput.setTextSize(12);
        codeInput.setGravity(Gravity.CENTER);
        codeInput.setPadding(dp(4), 0, dp(4), 0);
        LinearLayout.LayoutParams codeLp = new LinearLayout.LayoutParams(dp(86), dp(38));
        codeLp.leftMargin = dp(6);
        header.addView(codeInput, codeLp);

        connectButton = new Button(this);
        connectButton.setText("CONNECT");
        connectButton.setMinHeight(dp(34));
        connectButton.setPadding(dp(6), 0, dp(6), 0);
        connectButton.setTextSize(11);
        LinearLayout.LayoutParams connectLp = new LinearLayout.LayoutParams(dp(96), dp(38));
        connectLp.leftMargin = dp(6);
        header.addView(connectButton, connectLp);
        connectButton.setOnClickListener(v -> {
            if (connected || connecting) disconnectUi();
            else connectFromFields();
        });

        channelArea = new LinearLayout(this);
        channelArea.setOrientation(LinearLayout.HORIZONTAL);
        LinearLayout.LayoutParams channelsLp = new LinearLayout.LayoutParams(-1, 0, 1f);
        channelsLp.topMargin = dp(8);
        channelsLp.bottomMargin = dp(8);
        root.addView(channelArea, channelsLp);

        buildMasterBar(root);
        setContentView(root);
        renderEmptyChannels();
    }

    private void buildMasterBar(LinearLayout root) {
        LinearLayout masters = new LinearLayout(this);
        masters.setGravity(Gravity.CENTER_VERTICAL);
        masters.setPadding(dp(10), dp(5), dp(10), dp(5));
        masters.setBackground(cardBackground(CARD, LINE, 8));
        root.addView(masters, new LinearLayout.LayoutParams(-1, dp(66)));

        LinearLayout mixBlock = new LinearLayout(this);
        mixBlock.setGravity(Gravity.CENTER_VERTICAL);
        mixBlock.setOrientation(LinearLayout.VERTICAL);
        masters.addView(mixBlock, new LinearLayout.LayoutParams(0, -1, 1f));
        LinearLayout hpBlock = new LinearLayout(this);
        hpBlock.setGravity(Gravity.CENTER_VERTICAL);
        hpBlock.setOrientation(LinearLayout.VERTICAL);
        LinearLayout.LayoutParams hpLp = new LinearLayout.LayoutParams(0, -1, 1f);
        hpLp.leftMargin = dp(14);
        masters.addView(hpBlock, hpLp);

        LinearLayout mixHead = new LinearLayout(this);
        mixHead.setGravity(Gravity.CENTER_VERTICAL);
        mixBlock.addView(mixHead);
        mixHead.addView(text("MIX MASTER", 11, TEXT, true), new LinearLayout.LayoutParams(dp(90), -2));
        mixMasterValue = text("85%", 11, MUTED, true);
        mixHead.addView(mixMasterValue, new LinearLayout.LayoutParams(0, -2, 1f));
        mixMasterMute = new CheckBox(this);
        mixMasterMute.setText("MUTE");
        mixMasterMute.setTextSize(10);
        mixHead.addView(mixMasterMute);
        mixMaster = new SeekBar(this);
        mixMaster.setMax(100);
        mixMaster.setProgress(85);
        mixBlock.addView(mixMaster, new LinearLayout.LayoutParams(-1, dp(24)));

        LinearLayout hpHead = new LinearLayout(this);
        hpHead.setGravity(Gravity.CENTER_VERTICAL);
        hpBlock.addView(hpHead);
        hpHead.addView(text("HEADPHONES", 11, TEXT, true), new LinearLayout.LayoutParams(dp(100), -2));
        hpMasterValue = text("65%", 11, MUTED, true);
        hpHead.addView(hpMasterValue, new LinearLayout.LayoutParams(0, -2, 1f));
        hpMasterMute = new CheckBox(this);
        hpMasterMute.setText("MUTE");
        hpMasterMute.setTextSize(10);
        hpHead.addView(hpMasterMute);
        hpMaster = new SeekBar(this);
        hpMaster.setMax(100);
        hpMaster.setProgress(65);
        hpBlock.addView(hpMaster, new LinearLayout.LayoutParams(-1, dp(24)));

        mixMaster.setOnSeekBarChangeListener(masterListener("mix", mixMasterValue));
        hpMaster.setOnSeekBarChangeListener(masterListener("headphones", hpMasterValue));
        mixMasterMute.setOnCheckedChangeListener((button, checked) -> {
            if (!applyingState) sendCommand(json("set_master", "mixMute", checked));
        });
        hpMasterMute.setOnCheckedChangeListener((button, checked) -> {
            if (!applyingState) sendCommand(json("set_master", "headphonesMute", checked));
        });
    }

    private SeekBar.OnSeekBarChangeListener masterListener(String key, TextView label) {
        return new SeekBar.OnSeekBarChangeListener() {
            @Override public void onProgressChanged(SeekBar bar, int progress, boolean fromUser) {
                label.setText(progress + "%");
                if (fromUser && !applyingState) sendCommand(json("set_master", key, progress / 100.0));
            }
            @Override public void onStartTrackingTouch(SeekBar bar) { }
            @Override public void onStopTrackingTouch(SeekBar bar) { }
        };
    }

    private void renderEmptyChannels() {
        channelArea.removeAllViews();
        strips.clear();
        for (int i = 0; i < 6; i++) {
            LinearLayout placeholder = new LinearLayout(this);
            placeholder.setGravity(Gravity.CENTER);
            placeholder.setBackground(cardBackground(CARD, LINE, 8));
            TextView label = text("Connect to PC", 11, MUTED, false);
            placeholder.addView(label);
            LinearLayout.LayoutParams cellLp = new LinearLayout.LayoutParams(0, -1, 1f);
            if (i > 0) cellLp.leftMargin = dp(6);
            channelArea.addView(placeholder, cellLp);
        }
    }

    private void renderState(JSONObject state) throws JSONException {
        applyingState = true;
        try {
            JSONArray channels = state.getJSONArray("channels");
            if (strips.isEmpty()) {
                channelArea.removeAllViews();
                for (int i = 0; i < Math.min(6, channels.length()); i++) {
                    ChannelStrip strip = new ChannelStrip(channels.getJSONObject(i));
                    strips.add(strip);
                    LinearLayout.LayoutParams cellLp = new LinearLayout.LayoutParams(0, -1, 1f);
                    if (i > 0) cellLp.leftMargin = dp(6);
                    channelArea.addView(strip.view, cellLp);
                }
            } else {
                for (int i = 0; i < Math.min(channels.length(), strips.size()); i++)
                    strips.get(i).apply(channels.getJSONObject(i));
            }
            JSONObject masters = state.getJSONObject("masters");
            if (!mixMaster.isPressed()) setSeek(mixMaster, mixMasterValue, masters.optDouble("mix", .85));
            if (!hpMaster.isPressed()) setSeek(hpMaster, hpMasterValue, masters.optDouble("headphones", .65));
            mixMasterMute.setChecked(masters.optBoolean("mixMute", false));
            hpMasterMute.setChecked(masters.optBoolean("headphonesMute", false));
        } finally {
            applyingState = false;
        }
    }

    private final class ChannelStrip {
        final String id;
        final String name;
        final LinearLayout view;
        final SeekBar mix;
        final SeekBar headphones;
        final TextView mixValue;
        final TextView hpValue;
        final CheckBox mute;
        final CheckBox solo;
        final Button fxButton;
        boolean gateEnabled;
        boolean eqEnabled;
        boolean compressorEnabled;
        boolean limiterEnabled;
        double inputGainDb;
        double pan;
        double gateThresholdDb;
        double eqLowDb;
        double eqMidDb;
        double eqHighDb;
        double compressorThresholdDb;
        double compressorRatio;
        double limiterCeilingDb;

        ChannelStrip(JSONObject data) throws JSONException {
            id = data.getString("id");
            name = data.optString("name", id);
            view = new LinearLayout(MainActivity.this);
            view.setOrientation(LinearLayout.VERTICAL);
            view.setPadding(dp(9), dp(7), dp(9), dp(5));
            view.setBackground(cardBackground(CARD, LINE, 8));

            LinearLayout heading = new LinearLayout(MainActivity.this);
            heading.setGravity(Gravity.CENTER_VERTICAL);
            view.addView(heading, new LinearLayout.LayoutParams(-1, dp(28)));
            TextView name = text(data.optString("name", id), 15, TEXT, true);
            heading.addView(name, new LinearLayout.LayoutParams(0, -2, 1f));
            mute = smallCheck("M");
            solo = smallCheck("S");
            mute.setChecked(data.optBoolean("mute", false));
            solo.setChecked(data.optBoolean("solo", false));
            heading.addView(mute);
            heading.addView(solo);

            TextView detail = text(data.optString("detail", ""), 9, MUTED, false);
            view.addView(detail, new LinearLayout.LayoutParams(-1, dp(17)));

            mixValue = text("MIX 0%", 10, MUTED, true);
            view.addView(mixValue, new LinearLayout.LayoutParams(-1, dp(17)));
            mix = new SeekBar(MainActivity.this);
            mix.setMax(100);
            view.addView(mix, new LinearLayout.LayoutParams(-1, dp(25)));

            hpValue = text("HP 0%", 10, MUTED, true);
            view.addView(hpValue, new LinearLayout.LayoutParams(-1, dp(17)));
            headphones = new SeekBar(MainActivity.this);
            headphones.setMax(100);
            view.addView(headphones, new LinearLayout.LayoutParams(-1, dp(25)));

            fxButton = new Button(MainActivity.this);
            fxButton.setText("PROCESSING · FX");
            fxButton.setTextSize(10);
            fxButton.setMinHeight(dp(28));
            fxButton.setPadding(dp(4), 0, dp(4), 0);
            view.addView(fxButton, new LinearLayout.LayoutParams(-1, dp(31)));
            fxButton.setOnClickListener(v -> showEffectsDialog());

            mix.setTag(this);
            headphones.setTag(this);
            mix.setOnSeekBarChangeListener(channelListener("mix", mixValue, "MIX"));
            headphones.setOnSeekBarChangeListener(channelListener("headphones", hpValue, "HP"));
            mute.setOnCheckedChangeListener((button, checked) -> {
                if (!applyingState) sendCommand(json("set_channel", "id", id, "mute", checked));
            });
            solo.setOnCheckedChangeListener((button, checked) -> {
                if (!applyingState) sendCommand(json("set_channel", "id", id, "solo", checked));
            });
            apply(data);
        }

        void apply(JSONObject data) {
            if (!mix.isPressed()) setSeek(mix, mixValue, data.optDouble("mix", 1), "MIX");
            if (!headphones.isPressed()) setSeek(headphones, hpValue, data.optDouble("headphones", 1), "HP");
            mute.setChecked(data.optBoolean("mute", false));
            solo.setChecked(data.optBoolean("solo", false));
            gateEnabled = data.optBoolean("gateEnabled", false);
            eqEnabled = data.optBoolean("eqEnabled", false);
            compressorEnabled = data.optBoolean("compressorEnabled", false);
            limiterEnabled = data.optBoolean("limiterEnabled", false);
            inputGainDb = data.optDouble("inputGainDb", 0);
            pan = data.optDouble("pan", 0);
            gateThresholdDb = data.optDouble("gateThresholdDb", -55);
            eqLowDb = data.optDouble("eqLowDb", 0);
            eqMidDb = data.optDouble("eqMidDb", 0);
            eqHighDb = data.optDouble("eqHighDb", 0);
            compressorThresholdDb = data.optDouble("compressorThresholdDb", -18);
            compressorRatio = data.optDouble("compressorRatio", 3);
            limiterCeilingDb = data.optDouble("limiterCeilingDb", -1);
            int active = (gateEnabled ? 1 : 0) + (eqEnabled ? 1 : 0) + (compressorEnabled ? 1 : 0) + (limiterEnabled ? 1 : 0);
            fxButton.setText("PROCESSING · " + active + "/4");
        }

        void sendEffect(String effect, boolean enabled) {
            sendCommand(json("set_effect", "id", id, "effect", effect, "enabled", enabled));
        }

        void showEffectsDialog() {
            LinearLayout list = new LinearLayout(MainActivity.this);
            list.setOrientation(LinearLayout.VERTICAL);
            list.setPadding(dp(18), dp(6), dp(18), dp(2));
            CheckBox gateBox = dialogCheck("Noise gate", gateEnabled);
            CheckBox eqBox = dialogCheck("3-band equalizer", eqEnabled);
            CheckBox compBox = dialogCheck("Compressor", compressorEnabled);
            CheckBox limitBox = dialogCheck("Peak limiter", limiterEnabled);
            list.addView(gateBox);
            list.addView(eqBox);
            list.addView(compBox);
            list.addView(limitBox);
            gateBox.setOnCheckedChangeListener((button, checked) -> sendEffect("gate", checked));
            eqBox.setOnCheckedChangeListener((button, checked) -> sendEffect("eq", checked));
            compBox.setOnCheckedChangeListener((button, checked) -> sendEffect("compressor", checked));
            limitBox.setOnCheckedChangeListener((button, checked) -> sendEffect("limiter", checked));

            addParameter(list, "Input gain", -60, 24, inputGainDb, "inputGainDb", " dB");
            addParameter(list, "Pan", -1, 1, pan, "pan", "");
            addParameter(list, "Gate threshold", -90, -5, gateThresholdDb, "gateThresholdDb", " dB");
            addParameter(list, "EQ low · 120 Hz", -18, 18, eqLowDb, "eqLowDb", " dB");
            addParameter(list, "EQ mid · 1 kHz", -18, 18, eqMidDb, "eqMidDb", " dB");
            addParameter(list, "EQ high · 9 kHz", -18, 18, eqHighDb, "eqHighDb", " dB");
            addParameter(list, "Compressor threshold", -60, 0, compressorThresholdDb, "compressorThresholdDb", " dB");
            addParameter(list, "Compressor ratio", 1, 20, compressorRatio, "compressorRatio", ":1");
            addParameter(list, "Limiter ceiling", -12, 0, limiterCeilingDb, "limiterCeilingDb", " dBFS");

            ScrollView scroll = new ScrollView(MainActivity.this);
            scroll.addView(list);
            new AlertDialog.Builder(MainActivity.this)
                    .setTitle(name + " · Processing")
                    .setView(scroll)
                    .setPositiveButton("Done", null)
                    .show();
        }

        void addParameter(LinearLayout target, String label, double minimum, double maximum,
                          double current, String key, String suffix) {
            LinearLayout block = new LinearLayout(MainActivity.this);
            block.setOrientation(LinearLayout.VERTICAL);
            block.setPadding(0, dp(5), 0, dp(3));
            LinearLayout titleRow = new LinearLayout(MainActivity.this);
            titleRow.setGravity(Gravity.CENTER_VERTICAL);
            TextView title = text(label, 12, TEXT, false);
            titleRow.addView(title, new LinearLayout.LayoutParams(0, -2, 1f));
            TextView value = text(formatValue(current, suffix), 11, MUTED, true);
            titleRow.addView(value);
            block.addView(titleRow);
            SeekBar parameter = new SeekBar(MainActivity.this);
            parameter.setMax(100);
            int initial = (int) Math.round((current - minimum) / (maximum - minimum) * 100.0);
            parameter.setProgress(Math.max(0, Math.min(100, initial)));
            parameter.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
                @Override public void onProgressChanged(SeekBar bar, int progress, boolean fromUser) {
                    double mapped = minimum + (maximum - minimum) * progress / 100.0;
                    value.setText(formatValue(mapped, suffix));
                    if (fromUser) sendCommand(json("set_channel", "id", id, key, mapped));
                }
                @Override public void onStartTrackingTouch(SeekBar bar) { }
                @Override public void onStopTrackingTouch(SeekBar bar) { }
            });
            block.addView(parameter, new LinearLayout.LayoutParams(-1, dp(25)));
            target.addView(block);
        }

        String formatValue(double value, String suffix) {
            return String.format(Locale.US, "%.1f%s", value, suffix);
        }

    }

    private SeekBar.OnSeekBarChangeListener channelListener(String key, TextView label, String prefix) {
        return new SeekBar.OnSeekBarChangeListener() {
            @Override public void onProgressChanged(SeekBar bar, int progress, boolean fromUser) {
                label.setText(prefix + " " + progress + "%");
                if (fromUser && !applyingState) {
                    Object tag = bar.getTag();
                    if (!(tag instanceof ChannelStrip)) return;
                    String id = ((ChannelStrip) tag).id;
                    sendCommand(json("set_channel", "id", id, key, progress / 100.0));
                }
            }
            @Override public void onStartTrackingTouch(SeekBar bar) { }
            @Override public void onStopTrackingTouch(SeekBar bar) { }
        };
    }

    private void setSeek(SeekBar bar, TextView label, double value) { setSeek(bar, label, value, ""); }
    private void setSeek(SeekBar bar, TextView label, double value, String prefix) {
        int progress = (int) Math.round(Math.max(0, Math.min(1, value)) * 100);
        bar.setProgress(progress);
        label.setText(prefix.isEmpty() ? progress + "%" : prefix + " " + progress + "%");
    }

    private CheckBox dialogCheck(String label, boolean checked) {
        CheckBox check = new CheckBox(this);
        check.setText(label);
        check.setTextSize(14);
        check.setChecked(checked);
        check.setPadding(0, dp(5), 0, dp(5));
        return check;
    }

    private CheckBox smallCheck(String label) {
        CheckBox check = new CheckBox(this);
        check.setText(label);
        check.setTextSize(10);
        check.setPadding(0, 0, 0, 0);
        check.setMinWidth(dp(28));
        return check;
    }

    private void connectFromFields() {
        String enteredHost = hostInput.getText().toString().trim();
        String enteredCode = codeInput.getText().toString().trim();
        if (enteredHost.isEmpty() || enteredCode.length() != 6) {
            statusText.setText("Enter PC IP and 6-digit code");
            return;
        }
        host = enteredHost;
        pairCode = enteredCode;
        manualDisconnect = false;
        connecting = true;
        statusText.setText("Connecting…");
        connectButton.setText("CANCEL");
        connectButton.setEnabled(true);
        getPreferences(Context.MODE_PRIVATE).edit().putString("host", host).apply();
        io.execute(() -> connectSocket(host, pairCode));
    }

    private void connectSocket(String address, String code) {
        int retrySeconds = 1;
        while (!manualDisconnect) {
            Socket newSocket = new Socket();
            try {
                // Publish the in-flight socket before connect() so the CANCEL
                // button can close it even while the TCP handshake is pending.
                synchronized (this) {
                    if (manualDisconnect) {
                        newSocket.close();
                        break;
                    }
                    socket = newSocket;
                    writer = null;
                }
                newSocket.connect(new InetSocketAddress(address, 8766), 4000);
                if (manualDisconnect) {
                    closeSocket();
                    return;
                }
                newSocket.setKeepAlive(true);
                newSocket.setTcpNoDelay(true);
                // The Windows client sends a state heartbeat every five seconds.
                // A read timeout detects half-open Wi-Fi/TCP sessions instead of
                // waiting for the operating system's much longer keep-alive timer.
                newSocket.setSoTimeout(15000);
                BufferedReader reader = new BufferedReader(new InputStreamReader(newSocket.getInputStream(), StandardCharsets.UTF_8));
                BufferedWriter newWriter = new BufferedWriter(new OutputStreamWriter(newSocket.getOutputStream(), StandardCharsets.UTF_8));
                synchronized (this) {
                    if (manualDisconnect) {
                        newSocket.close();
                        socket = null;
                        writer = null;
                        return;
                    }
                    writer = newWriter;
                }
                sendRaw(new JSONObject().put("type", "auth").put("code", code));
                String first = reader.readLine();
                if (first == null) throw new IOException("PC closed the connection");
                JSONObject response = new JSONObject(first);
                if (!"auth_ok".equals(response.optString("type"))) {
                    if ("auth_error".equals(response.optString("type")))
                        throw new PairingException(response.optString("message", "Pairing failed"));
                    throw new IOException("Invalid authentication response");
                }
                if (manualDisconnect) {
                    closeSocket();
                    return;
                }

                connected = true;
                connecting = false;
                retrySeconds = 1;
                JSONObject initialState = response.getJSONObject("state");
                runOnUiThread(() -> {
                    if (manualDisconnect || !connected) return;
                    statusText.setText("Connected · " + address);
                    connectButton.setText("DISCONNECT");
                    hostInput.setVisibility(View.GONE);
                    codeInput.setVisibility(View.GONE);
                    connectButton.setEnabled(true);
                    try { renderState(initialState); } catch (JSONException e) { statusText.setText("Invalid state received"); }
                });

                String line;
                while ((line = reader.readLine()) != null) {
                    JSONObject message = new JSONObject(line);
                    if ("state".equals(message.optString("type"))) {
                        JSONObject nextState = message.getJSONObject("state");
                        runOnUiThread(() -> {
                            try { renderState(nextState); } catch (JSONException ignored) { }
                        });
                    }
                }
                throw new IOException("Connection closed");
            } catch (PairingException ex) {
                connected = false;
                connecting = false;
                closeSocket();
                if (manualDisconnect) return;
                runOnUiThread(() -> {
                    statusText.setText("Pairing failed · " + ex.getMessage());
                    connectButton.setText("CONNECT");
                    connectButton.setEnabled(true);
                    hostInput.setVisibility(View.VISIBLE);
                    codeInput.setVisibility(View.VISIBLE);
                    renderEmptyChannels();
                });
                return;
            } catch (Exception ex) {
                try { newSocket.close(); } catch (IOException ignored) { }
                closeSocket();
                if (manualDisconnect) break;

                connected = false;
                connecting = true;
                final int waitSeconds = retrySeconds;
                runOnUiThread(() -> {
                    if (manualDisconnect) return;
                    statusText.setText("Connection lost · retrying in " + waitSeconds + "s");
                    connectButton.setText("CANCEL");
                    connectButton.setEnabled(true);
                    hostInput.setVisibility(View.VISIBLE);
                    codeInput.setVisibility(View.VISIBLE);
                    renderEmptyChannels();
                });

                try {
                    Thread.sleep(waitSeconds * 1000L);
                } catch (InterruptedException interrupted) {
                    Thread.currentThread().interrupt();
                    break;
                }
                retrySeconds = Math.min(5, retrySeconds * 2);
            }
        }

        connected = false;
        connecting = false;
    }

    private static final class PairingException extends Exception {
        PairingException(String message) { super(message); }
    }

    private void sendCommand(JSONObject command) {
        if (!connected) return;

        // Bind queued writes to the exact socket session that was connected when
        // the command was issued. A delayed write from an old session must never
        // leak into a newly reconnected session.
        final BufferedWriter target;
        synchronized (this) {
            target = writer;
        }
        if (target == null) return;

        sendIo.execute(() -> {
            try {
                sendRaw(target, command);
            } catch (Exception ex) {
                boolean stillCurrent;
                synchronized (this) {
                    stillCurrent = writer == target;
                }
                if (!stillCurrent) return;

                closeSocket();
                runOnUiThread(() -> {
                    if (!manualDisconnect)
                        statusText.setText("Connection lost · reconnecting…");
                });
            }
        });
    }

    private void sendRaw(JSONObject command) throws IOException {
        BufferedWriter current;
        synchronized (this) { current = writer; }
        if (current == null) throw new IOException("Not connected");
        sendRaw(current, command);
    }

    private void sendRaw(BufferedWriter target, JSONObject command) throws IOException {
        if (target == null) throw new IOException("Not connected");
        synchronized (target) {
            target.write(command.toString());
            target.newLine();
            target.flush();
        }
    }

    private void disconnectUi() {
        manualDisconnect = true;
        connecting = false;
        closeSocket();
        statusText.setText("Not connected");
        connectButton.setText("CONNECT");
        connectButton.setEnabled(true);
        hostInput.setVisibility(View.VISIBLE);
        codeInput.setVisibility(View.VISIBLE);
        renderEmptyChannels();
    }

    private void closeSocket() {
        connected = false;
        synchronized (this) {
            try { if (socket != null) socket.close(); } catch (IOException ignored) { }
            socket = null;
            writer = null;
        }
    }

    private JSONObject json(Object... pairs) {
        JSONObject result = new JSONObject();
        try {
            for (int i = 0; i + 1 < pairs.length; i += 2) result.put(String.valueOf(pairs[i]), pairs[i + 1]);
        } catch (JSONException ignored) { }
        return result;
    }

    private TextView text(String value, int size, int color, boolean bold) {
        TextView view = new TextView(this);
        view.setText(value);
        view.setTextSize(size);
        view.setTextColor(color);
        if (bold) view.setTypeface(Typeface.DEFAULT, Typeface.BOLD);
        view.setGravity(Gravity.CENTER_VERTICAL);
        view.setMaxLines(1);
        return view;
    }

    private GradientDrawable cardBackground(int color, int stroke, int radius) {
        GradientDrawable shape = new GradientDrawable();
        shape.setColor(color);
        shape.setCornerRadius(dp(radius));
        shape.setStroke(dp(1), stroke);
        return shape;
    }

    private int dp(float value) { return Math.round(value * getResources().getDisplayMetrics().density); }

    @Override
    protected void onDestroy() {
        manualDisconnect = true;
        closeSocket();
        io.shutdownNow();
        sendIo.shutdownNow();
        heartbeat.shutdownNow();
        super.onDestroy();
    }
}
