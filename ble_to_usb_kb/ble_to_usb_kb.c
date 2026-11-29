// BLE serial (iPad) -> USB HID keyboard (target, via cable)
#include <furi.h>
#include <furi_hal.h>
#include <furi_hal_usb.h>
#include <furi_hal_usb_hid.h>
#include <gui/gui.h>
#include <input/input.h>
#include <bt/bt_service/bt.h>
#include <profiles/serial_profile.h>

#define KEY_DELAY_MS 6

typedef struct {
    Gui* gui;
    ViewPort* view_port;
    FuriMessageQueue* events;
    FuriStreamBuffer* rx;
    Bt* bt;
    FuriHalBleProfileBase* ble;
    FuriHalUsbInterface* usb_prev;
    volatile bool ble_connected;
    volatile uint32_t typed;
    volatile uint32_t rx_bytes;
} App;

#define K_ENTER 0x28
#define K_ESC 0x29
#define K_BKSP 0x2A
#define K_TAB 0x2B
#define K_DEL 0x4C
#define K_RIGHT 0x4F
#define K_LEFT 0x50
#define K_DOWN 0x51
#define K_UP 0x52

static bool ascii_to_key(uint8_t c, uint16_t* key) {
    uint16_t k = 0;
    bool shift = false;
    if(c >= 'a' && c <= 'z') {
        k = 0x04 + (c - 'a');
    } else if(c >= 'A' && c <= 'Z') {
        k = 0x04 + (c - 'A');
        shift = true;
    } else if(c >= '1' && c <= '9') {
        k = 0x1E + (c - '1');
    } else if(c == '0') {
        k = 0x27;
    } else {
        static const char shifted[] = "!@#$%^&*()";
        const char* p = NULL;
        switch(c) {
        case ' ': k = 0x2C; break;
        case '-': k = 0x2D; break;
        case '_': k = 0x2D; shift = true; break;
        case '=': k = 0x2E; break;
        case '+': k = 0x2E; shift = true; break;
        case '[': k = 0x2F; break;
        case '{': k = 0x2F; shift = true; break;
        case ']': k = 0x30; break;
        case '}': k = 0x30; shift = true; break;
        case '\\': k = 0x31; break;
        case '|': k = 0x31; shift = true; break;
        case ';': k = 0x33; break;
        case ':': k = 0x33; shift = true; break;
        case '\'': k = 0x34; break;
        case '"': k = 0x34; shift = true; break;
        case '`': k = 0x35; break;
        case '~': k = 0x35; shift = true; break;
        case ',': k = 0x36; break;
        case '<': k = 0x36; shift = true; break;
        case '.': k = 0x37; break;
        case '>': k = 0x37; shift = true; break;
        case '/': k = 0x38; break;
        case '?': k = 0x38; shift = true; break;
        default:
            p = (c != 0) ? strchr(shifted, c) : NULL;
            if(p) {
                k = 0x1E + (p - shifted);
                shift = true;
            } else {
                return false;
            }
        }
    }
    *key = k | (shift ? KEY_MOD_LEFT_SHIFT : 0);
    return true;
}

static void tap(App* app, uint16_t key) {
    if(!furi_hal_hid_is_connected()) return;
    furi_hal_hid_kb_press(key);
    furi_delay_ms(KEY_DELAY_MS);
    furi_hal_hid_kb_release(key);
    furi_delay_ms(KEY_DELAY_MS);
    app->typed++;
}

typedef enum { StNormal, StEsc, StCsi } ParseState;

static void handle_byte(App* app, uint8_t c, ParseState* st, uint8_t* prev) {
    if(*st == StEsc) {
        if(c == '[') {
            *st = StCsi;
            return;
        }
        tap(app, K_ESC);
        *st = StNormal; // then handle c normally
    } else if(*st == StCsi) {
        *st = StNormal;
        if(c == 'A') tap(app, K_UP);
        else if(c == 'B') tap(app, K_DOWN);
        else if(c == 'C') tap(app, K_RIGHT);
        else if(c == 'D') tap(app, K_LEFT);
        else if(c == '3') *st = StCsi; // ESC[3~ = Delete, wait for '~'
        else if(c == '~') tap(app, K_DEL);
        return;
    }

    if(c == 27) {
        *st = StEsc;
    } else if(c == '\r' || (c == '\n' && *prev != '\r')) {
        tap(app, K_ENTER);
    } else if(c == '\n') {
        // second half of CRLF
    } else if(c == 8 || c == 127) {
        tap(app, K_BKSP);
    } else if(c == '\t') {
        tap(app, K_TAB);
    } else if(c >= 1 && c <= 26) {
        tap(app, (0x04 + (c - 1)) | KEY_MOD_LEFT_CTRL);
    } else {
        uint16_t key;
        if(ascii_to_key(c, &key)) tap(app, key);
    }
    *prev = c;
}

// BLE callback: runs in BLE thread, keep tiny. Returns free buffer space.
static uint16_t ble_serial_cb(SerialServiceEvent event, void* ctx) {
    App* app = ctx;
    if(event.event == SerialServiceEventTypeDataReceived) {
        app->rx_bytes += event.data.size;
        furi_stream_buffer_send(app->rx, event.data.buffer, event.data.size, 0);
    }
    return furi_stream_buffer_spaces_available(app->rx);
}

static void bt_status_cb(BtStatus status, void* ctx) {
    App* app = ctx;
    app->ble_connected = (status == BtStatusConnected);
    view_port_update(app->view_port);
}

static void draw_cb(Canvas* canvas, void* ctx) {
    App* app = ctx;
    char line[32];
    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 12, "BLE > USB Keyboard");
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 2, 26, app->ble_connected ? "Bluetooth Device: connected" : "Bluetooth Device: waiting");
    canvas_draw_str(canvas, 2, 38, furi_hal_hid_is_connected() ? "Target: USB keyboard ready" : "Target: no USB host");
    snprintf(line, sizeof(line), "BLE bytes: %lu", (unsigned long)app->rx_bytes);
    canvas_draw_str(canvas, 2, 50, line);
    snprintf(line, sizeof(line), "Keys typed: %lu  (Back=exit)", (unsigned long)app->typed);
    canvas_draw_str(canvas, 2, 62, line);
}

static void input_cb(InputEvent* ev, void* ctx) {
    App* app = ctx;
    furi_message_queue_put(app->events, ev, 0);
}

int32_t ble_to_usb_kb_app(void* p) {
    UNUSED(p);
    App* app = malloc(sizeof(App));
    memset(app, 0, sizeof(App));
    app->events = furi_message_queue_alloc(8, sizeof(InputEvent));
    app->rx = furi_stream_buffer_alloc(1024, 1);

    // USB HID toward the target
    app->usb_prev = furi_hal_usb_get_config();
    furi_hal_usb_unlock();
    furi_check(furi_hal_usb_set_config(&usb_hid, NULL));

    // BLE serial toward the iPad
    app->bt = furi_record_open(RECORD_BT);
    bt_disconnect(app->bt);
    furi_delay_ms(200);
    app->ble = bt_profile_start(app->bt, ble_profile_serial, NULL);
    furi_check(app->ble);
    ble_profile_serial_set_event_callback(app->ble, 1024, ble_serial_cb, app);
    furi_hal_bt_start_advertising();
    bt_set_status_changed_callback(app->bt, bt_status_cb, app);

    app->view_port = view_port_alloc();
    view_port_draw_callback_set(app->view_port, draw_cb, app);
    view_port_input_callback_set(app->view_port, input_cb, app);
    app->gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(app->gui, app->view_port, GuiLayerFullscreen);

    ParseState st = StNormal;
    uint8_t prev = 0;
    bool running = true;
    bool was_connected = false;
    uint32_t connect_tick = 0;
    int reasserts = 0;
    uint32_t last_rx = 0;
    InputEvent ev;
    while(running) {
        if(furi_message_queue_get(app->events, &ev, 15) == FuriStatusOk) {
            if(ev.type == InputTypeShort && ev.key == InputKeyBack) running = false;
        }
        // The Bt service installs its own (RPC) serial callback when a phone
        // connects, replacing ours. Re-install ours shortly after connecting.
        bool conn = app->ble_connected;
        if(conn && !was_connected) {
            connect_tick = furi_get_tick();
            reasserts = 0;
        }
        was_connected = conn;
        if(conn && reasserts < 3 &&
           (furi_get_tick() - connect_tick) > (uint32_t)(500 + reasserts * 700)) {
            ble_profile_serial_set_event_callback(app->ble, 1024, ble_serial_cb, app);
            reasserts++;
        }

        uint32_t before = app->typed;
        uint8_t c;
        while(furi_stream_buffer_receive(app->rx, &c, 1, 0) == 1) {
            handle_byte(app, c, &st, &prev);
        }
        if(st == StEsc && furi_stream_buffer_is_empty(app->rx)) {
            tap(app, K_ESC); // lone Escape
            st = StNormal;
        }
        if(app->typed != before || app->rx_bytes != last_rx) {
            last_rx = app->rx_bytes;
            view_port_update(app->view_port);
        }
    }

    gui_remove_view_port(app->gui, app->view_port);
    furi_record_close(RECORD_GUI);
    view_port_free(app->view_port);

    furi_hal_hid_kb_release_all();
    bt_set_status_changed_callback(app->bt, NULL, NULL);
    ble_profile_serial_set_event_callback(app->ble, 0, NULL, NULL);
    bt_disconnect(app->bt);
    furi_delay_ms(200);
    furi_check(bt_profile_restore_default(app->bt));
    furi_record_close(RECORD_BT);

    furi_hal_usb_set_config(app->usb_prev, NULL);

    furi_stream_buffer_free(app->rx);
    furi_message_queue_free(app->events);
    free(app);
    return 0;
}
