#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <TFT_eSPI.h>
#include <time.h>
#include <LilyGo_AMOLED.h>
#include <LV_Helper.h>
#include <lvgl.h>
#include <Preferences.h>

#include "secrets.h"

LilyGo_Class amoled;

static const char* FW_VERSION = "v0.7.1";

static lv_obj_t* tileview;
static lv_obj_t* t1;              // Tile #1: start screen (FR-01)
static lv_obj_t* t2;              // Tile #2: settings screen (FR-04)
static lv_obj_t* t3;              // Tile #3: departure screen (FR-02)
static lv_obj_t* t1_label;
static lv_obj_t* t2_label;
static lv_obj_t* t3_label;

// Settings (FR-05, FR-06)
static const char* STOPS[] = {"Campus Grasvik", "Karlskrona C", "Karlskrona centrum", "Handelshamnen", "Lyckeby centrum"};
static const int STOP_COUNT = 5;
// Trafiklab stop IDs, same order as STOPS (FR-02, FR-05)
static const char* STOP_IDS[] = {"740032188", "740000230", "740023372", "740020699", "740000663"};
static const char* TYPE_OPTIONS = "All\nBus\nTrain\nFerry";
// The same types as Trafiklab names them in the live data, in dropdown order (FR-06)
static const char* TYPE_API[] = {"", "BUS", "TRAIN", "BOAT"};

static String stop_id = STOP_IDS[0];   // the chosen stop; can be any stop found by search (FR-05)
static String stop_name = STOPS[0];
static int current_type = 0;      // 0 = All
static lv_obj_t* stop_btn;        // shows the chosen stop and opens the stop picker (FR-05)
static lv_obj_t* type_dropdown;
static lv_obj_t* departure_list;

// Live departure data from Trafiklab (FR-02)
static JsonDocument live_data;
static bool live_ok = false;      // true when the last download worked
static lv_obj_t* data_label;      // shows the Trafiklab attribution (NF-03)

// Saved default settings, kept in the ESP32 flash memory (FR-07, FR-08)
static Preferences prefs;
static lv_obj_t* settings_status; // short message after saving or resetting

// Wi-Fi and live data status on the settings screen (FR-11)
static lv_obj_t* wifi_label;
static lv_obj_t* live_label;
static int last_http_code = 0;          // HTTP code from the last Trafiklab call, 0 = no call yet
static uint32_t last_update_ms = 0;     // millis() when the live data last worked

// Journey selection (FR-12, FR-13, FR-14)
static lv_obj_t* t4;                    // Tile #4: journey screen (FR-12)
static lv_obj_t* t4_label;
static lv_obj_t* from_btn;              // shows the start stop and opens the stop picker (FR-13)
static lv_obj_t* to_btn;                // shows the destination stop and opens the stop picker (FR-13)
static lv_obj_t* journey_list;          // the chosen journey (FR-14)
static String from_id = "";             // stop ID of the chosen start stop
static String to_id = "";               // stop ID of the chosen destination stop

// Stop picker: one full-screen pop-up used for every stop choice (FR-05, FR-13)
static lv_obj_t* picker;
static lv_obj_t* picker_area;           // search field
static lv_obj_t* picker_target;         // the stop button that opened the picker
static lv_obj_t* result_list;           // saved stops or search results
static lv_obj_t* keyboard;              // on-screen keyboard, shown when the search field is tapped
static JsonDocument search_data;        // results of the last stop search

// Function: Sets a tile to dark or light colours
static void apply_tile_colors(lv_obj_t* tile, lv_obj_t* label, bool dark)
{
  // Background
  lv_obj_set_style_bg_opa(tile, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(tile, dark ? lv_color_black() : lv_color_white(), 0);

  // Text
  lv_obj_set_style_text_color(label, dark ? lv_color_white() : lv_color_black(), 0);
}

// Function: Creates a white label in the given font
static lv_obj_t* add_label(lv_obj_t* parent, const char* text, const lv_font_t* font)
{
  lv_obj_t* label = lv_label_create(parent);
  lv_label_set_text(label, text);
  lv_obj_set_style_text_font(label, font, 0);
  lv_obj_set_style_text_color(label, lv_color_white(), 0);
  return label;
}

// Function: Creates a button with a text on it
static lv_obj_t* add_button(lv_obj_t* parent, const char* text, lv_event_cb_t on_click)
{
  lv_obj_t* btn = lv_btn_create(parent);
  lv_obj_t* label = add_label(btn, text, &lv_font_montserrat_20);
  lv_obj_center(label);
  lv_obj_add_event_cb(btn, on_click, LV_EVENT_CLICKED, NULL);
  return btn;
}

// Function: Places the children of a tile top to bottom
static void make_column(lv_obj_t* tile)
{
  lv_obj_set_style_pad_all(tile, 12, 0);
  lv_obj_set_style_pad_row(tile, 8, 0);
  lv_obj_set_flex_flow(tile, LV_FLEX_FLOW_COLUMN);
}

// Function: Replaces å, ä, and ö, since the screen fonts do not have them
static String to_ascii(String s)
{
  s.replace("å", "a"); s.replace("ä", "a"); s.replace("ö", "o");
  s.replace("Å", "A"); s.replace("Ä", "A"); s.replace("Ö", "O");
  return s;
}

// Function: Removes the municipality and å, ä, ö from a stop name, e.g. "Bergåsa station (Karlskrona kn)" -> "Bergasa station" (FR-14)
static String short_name(String s)
{
  int cut = s.indexOf(" (");
  return to_ascii(cut > 0 ? s.substring(0, cut) : s);
}

// Function: Downloads a web address and reads the JSON answer into doc; returns the HTTP code (200 = OK, -100 = answer could not be read)
static int get_json(const String& url, JsonDocument& doc, JsonDocument* filter = nullptr)
{
  WiFiClientSecure client;
  client.setInsecure();           // skip certificate check for now
  HTTPClient http;
  http.useHTTP10(true);           // plain (not chunked) answer, so it can be read as a stream
  http.begin(client, url);
  int code = http.GET();

  if (code == 200) {
    // A filter keeps only the fields we use, since some answers are large
    DeserializationError error = filter ? deserializeJson(doc, http.getStream(), DeserializationOption::Filter(*filter))
                                        : deserializeJson(doc, http.getStream());
    if (error) code = -100;
  }
  http.end();
  return code;
}

// Function: Creates a black list that places its children top to bottom and scrolls when full
static lv_obj_t* add_list(lv_obj_t* parent)
{
  lv_obj_t* list = lv_obj_create(parent);
  lv_obj_set_width(list, lv_pct(100));
  lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_bg_color(list, lv_color_black(), 0);
  lv_obj_set_style_border_width(list, 0, 0);
  return list;
}

// Function: Writes "<prefix><name>" on a stop button, e.g. "From: Karlskrona C" (FR-05, FR-13)
static void set_stop_text(lv_obj_t* btn, const char* prefix, const String& name)
{
  lv_label_set_text(lv_obj_get_child(btn, 0), (String(prefix) + name).c_str());
}

// Function: Downloads live departures for the chosen stop from Trafiklab (FR-02, FR-05)
static void load_live_departures()
{
  live_ok = false;
  if (WiFi.status() != WL_CONNECTED) return;

  String url = String("https://realtime-api.trafiklab.se/v1/departures/") + stop_id + "?key=" + TRAFIKLAB_API_KEY;

  int code = get_json(url, live_data);
  last_http_code = code;          // shown on the settings screen (FR-11)
  Serial.printf("Live data for %s: HTTP %d\n", stop_name.c_str(), code);

  live_ok = (code == 200);
  if (live_ok) last_update_ms = millis();
}

// Function: Shows the live departures for the chosen stop and transport type (FR-02)
static void show_live_departures()
{
  int shown = 0;
  for (JsonObject dep : live_data["departures"].as<JsonArray>()) {
    String type = dep["route"]["transport_mode"] | "";
    if (current_type != 0 && type != TYPE_API[current_type]) continue;

    String time = dep["scheduled"] | "";              // e.g. "2026-11-17T12:05:00"
    String line = dep["route"]["designation"] | "";
    String dest = to_ascii(dep["route"]["direction"] | "");
    int delay_min = (dep["delay"] | 0) / 60;          // delay is given in seconds
    bool cancelled = dep["canceled"] | false;

    String status = "On time";
    if (cancelled)          status = "Cancelled";
    else if (delay_min > 0) status = "+" + String(delay_min) + " min";

    String row = time.substring(11, 16) + "   " + line + "   " + dest + "   " + status;
    lv_obj_t* label = add_label(departure_list, row.c_str(), &lv_font_montserrat_20);
    lv_obj_set_width(label, lv_pct(100));
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    if (cancelled)          lv_obj_set_style_text_color(label, lv_color_hex(0xFF5252), 0);  // red
    else if (delay_min > 0) lv_obj_set_style_text_color(label, lv_color_hex(0xFFD740), 0);  // yellow

    if (++shown >= 15) break;     // keep the list short
  }

  if (shown == 0) add_label(departure_list, "No departures of this type.", &lv_font_montserrat_20);
  lv_label_set_text(data_label, "Data: Trafiklab.se (CC BY 4.0)");
}

// Function: Shows the departures for the chosen stop and transport type (FR-02)
static void show_departures()
{
  lv_label_set_text(t3_label, stop_name.c_str());
  lv_obj_clean(departure_list);

  // Live data from Trafiklab (FR-02)
  if (live_ok) {
    show_live_departures();
    return;
  }
  // No live data: tell the user instead of showing old or fake departures
  add_label(departure_list, "No live data. Check the Wi-Fi connection.", &lv_font_montserrat_20);
  lv_label_set_text(data_label, "");
}

// Function: Reads the saved default stop and transport type, if there are any (FR-07)
static void load_defaults()
{
  prefs.begin("settings", true);                    // true = read only
  stop_id = prefs.getString("stop_id", STOP_IDS[0]);   // ID and name, since any stop can be saved
  stop_name = prefs.getString("stop_name", STOPS[0]);
  current_type = prefs.getInt("type", 0);
  prefs.end();

  // Guard against old or broken values
  if (current_type < 0 || current_type > 3) current_type = 0;
}

// Function: Saves the current stop and transport type as the default (FR-07)
static void on_save_clicked(lv_event_t* e)
{
  LV_UNUSED(e);
  prefs.begin("settings", false);
  prefs.putString("stop_id", stop_id);
  prefs.putString("stop_name", stop_name);
  prefs.putInt("type", current_type);
  prefs.end();

  lv_label_set_text(settings_status, "Saved as default");
  Serial.printf("Saved default: %s, type %d\n", stop_name.c_str(), current_type);
}

// Function: Goes back to the saved default stop and transport type (FR-08)
static void on_reset_clicked(lv_event_t* e)
{
  LV_UNUSED(e);
  load_defaults();
  set_stop_text(stop_btn, "Stop: ", stop_name);
  lv_dropdown_set_selected(type_dropdown, current_type);
  load_live_departures();
  show_departures();

  lv_label_set_text(settings_status, "Reset to default");
  Serial.printf("Reset to default: %s, type %d\n", stop_name.c_str(), current_type);
}

// Funktion: Manually refreshes departure data from Trafiklab
static void on_refresh_clicked(lv_event_t* e)
{
  LV_UNUSED(e);

  load_live_departures();
  show_departures();

  lv_label_set_text(settings_status, "Departures refreshed");
  Serial.println("Departure data manually refreshed.");
}

// Function: Shows departures for the transport type chosen in the dropdown (FR-06)
static void on_type_changed(lv_event_t* e)
{
  LV_UNUSED(e);
  current_type = lv_dropdown_get_selected(type_dropdown);
  show_departures();
}

// Function: Goes to the departure screen
static void on_show_clicked(lv_event_t* e)
{
  LV_UNUSED(e);
  lv_obj_set_tile(tileview, t3, LV_ANIM_ON);
}

// Function: Goes back to the settings screen
static void on_change_clicked(lv_event_t* e)
{
  LV_UNUSED(e);
  lv_obj_set_tile(tileview, t2, LV_ANIM_ON);
}

// Function: Shows the Wi-Fi and live data status on the settings screen, runs every second (FR-11)
static void update_status(lv_timer_t* timer)
{
  LV_UNUSED(timer);
  bool wifi_ok = WiFi.status() == WL_CONNECTED;

  if (wifi_ok) lv_label_set_text_fmt(wifi_label, "Wi-Fi: Connected (%s)", WiFi.SSID().c_str());
  else         lv_label_set_text(wifi_label, "Wi-Fi: Not connected");

  if (!wifi_ok)                 lv_label_set_text(live_label, "Live data: No connection");
  else if (last_http_code == 0) lv_label_set_text(live_label, "Live data: Not loaded yet");
  else if (last_http_code == 401 || last_http_code == 403)
                                lv_label_set_text_fmt(live_label, "Live data: Error, check the API key (HTTP %d)", last_http_code);
  else if (!live_ok)            lv_label_set_text_fmt(live_label, "Live data: Error (HTTP %d)", last_http_code);
  else                          lv_label_set_text_fmt(live_label, "Live data: OK, updated %lu s ago",
                                                      (unsigned long)((millis() - last_update_ms) / 1000));
}

// Function: Creates a label that wraps onto more lines when the text is long
static lv_obj_t* add_row(lv_obj_t* parent, const String& text)
{
  lv_obj_t* label = add_label(parent, text.c_str(), &lv_font_montserrat_20);
  lv_obj_set_width(label, lv_pct(100));
  lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
  return label;
}

// Function: Searches Trafiklab for stops whose name matches the text (FR-05, FR-13)
static bool search_stops(String text)
{
  if (WiFi.status() != WL_CONNECTED || text.length() == 0) return false;
  text.replace(" ", "%20");       // a web address cannot contain spaces

  String url = String("https://realtime-api.trafiklab.se/v1/stops/name/") + text + "?key=" + TRAFIKLAB_API_KEY;

  // Only keep the stop ID and name
  JsonDocument filter;
  filter["stop_groups"][0]["id"] = true;
  filter["stop_groups"][0]["name"] = true;

  int code = get_json(url, search_data, &filter);
  Serial.printf("Stop search \"%s\": HTTP %d\n", text.c_str(), code);
  return code == 200;
}

// Function: Hides the stop picker and its keyboard (FR-05, FR-13)
static void close_picker()
{
  lv_obj_add_flag(keyboard, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(picker, LV_OBJ_FLAG_HIDDEN);
}

// Function: Uses the tapped stop for the button that opened the picker (FR-05, FR-13)
static void on_result_clicked(lv_event_t* e)
{
  lv_obj_t* btn = lv_event_get_current_target(e);
  int index = (int)(intptr_t)lv_obj_get_user_data(btn);   // which result was tapped

  JsonObject stop = search_data["stop_groups"][index];
  String id = stop["id"] | "";
  String name = to_ascii(stop["name"] | "");
  Serial.printf("Chosen stop: %s (%s)\n", name.c_str(), id.c_str());

  if (picker_target == stop_btn) {          // departure stop (FR-05)
    stop_id = id;
    stop_name = name;
    set_stop_text(stop_btn, "Stop: ", name);
    load_live_departures();
    show_departures();
  } else if (picker_target == from_btn) {   // journey start (FR-13)
    from_id = id;
    set_stop_text(from_btn, "From: ", name);
  } else {                                  // journey destination (FR-13)
    to_id = id;
    set_stop_text(to_btn, "To: ", name);
  }
  close_picker();
}

// Function: Lists the stops in search_data as buttons, at most 6 (FR-05, FR-13)
static void show_search_results()
{
  lv_obj_clean(result_list);
  int shown = 0;
  for (JsonObject stop : search_data["stop_groups"].as<JsonArray>()) {
    String name = to_ascii(stop["name"] | "");
    lv_obj_t* btn = add_button(result_list, name.c_str(), on_result_clicked);
    lv_obj_set_width(btn, lv_pct(100));
    lv_obj_set_user_data(btn, (void*)(intptr_t)shown);    // remember which result this is
    if (++shown >= 6) break;
  }
  if (shown == 0) add_row(result_list, "No stops found");
}

// Function: Opens the stop picker with the saved Karlskrona stops (FR-05, FR-13)
static void on_stop_btn_clicked(lv_event_t* e)
{
  picker_target = lv_event_get_current_target(e);

  // Put the saved stops in the same format as a search answer, so the same buttons can be used
  JsonArray stops = search_data["stop_groups"].to<JsonArray>();
  for (int i = 0; i < STOP_COUNT; i++) {
    JsonObject stop = stops.add<JsonObject>();
    stop["id"] = STOP_IDS[i];
    stop["name"] = STOPS[i];
  }
  show_search_results();
  lv_textarea_set_text(picker_area, "");
  lv_obj_clear_flag(picker, LV_OBJ_FLAG_HIDDEN);
}

// Function: Creates a full-width button that shows a stop and opens the stop picker (FR-05, FR-13)
static lv_obj_t* add_stop_button(lv_obj_t* parent, const char* prefix, const String& name)
{
  lv_obj_t* btn = add_button(parent, "", on_stop_btn_clicked);
  lv_obj_set_width(btn, lv_pct(100));
  set_stop_text(btn, prefix, name);
  return btn;
}

// Function: Shows the keyboard when the search field is tapped (FR-05, FR-13)
static void on_search_clicked(lv_event_t* e)
{
  LV_UNUSED(e);
  lv_keyboard_set_textarea(keyboard, picker_area);   // the keyboard forgets it when closed
  lv_obj_clear_flag(keyboard, LV_OBJ_FLAG_HIDDEN);
}

// Function: Searches for stops when OK is pressed, or just hides the keyboard (FR-05, FR-13)
static void on_keyboard_done(lv_event_t* e)
{
  lv_obj_add_flag(keyboard, LV_OBJ_FLAG_HIDDEN);
  if (lv_event_get_code(e) != LV_EVENT_READY) return;     // the keyboard button only closes it

  lv_obj_clean(result_list);
  add_row(result_list, "Searching...");
  lv_refr_now(NULL);              // draw "Searching..." before waiting for the answer

  if (search_stops(lv_textarea_get_text(picker_area))) {
    show_search_results();
  } else {
    lv_obj_clean(result_list);
    add_row(result_list, "Search failed. Check the Wi-Fi connection.");
  }
}

// Function: Closes the stop picker without changing the stop (FR-05, FR-13)
static void on_close_clicked(lv_event_t* e)
{
  LV_UNUSED(e);
  close_picker();
}

// Function: Shows one journey: departure time at the start and at every stop where you change (FR-14)
static void show_journey(JsonObject trip)
{
  JsonArray legs = trip["LegList"]["Leg"].as<JsonArray>();
  JsonObject last = legs[legs.size() - 1];

  // Count the rides (JNY legs); changes = rides - 1
  int rides = 0;
  for (JsonObject leg : legs) if (String(leg["type"] | "") == "JNY") rides++;
  String arrive = String(last["Destination"]["time"] | "").substring(0, 5);
  int changes = rides > 0 ? rides - 1 : 0;
  add_row(journey_list, "Arrives " + arrive + ", " + String(changes) + (changes == 1 ? " change" : " changes"));

  // One row per part of the journey
  for (JsonObject leg : legs) {
    String type = leg["type"] | "";
    String time = String(leg["Origin"]["time"] | "").substring(0, 5);   // e.g. "12:05:00" -> "12:05"
    String from = short_name(leg["Origin"]["name"] | "");
    String to = short_name(leg["Destination"]["name"] | "");

    if (type == "JNY") add_row(journey_list, time + "  " + from + ": " + to_ascii(leg["name"] | "") + " to " + to);
    else               add_row(journey_list, time + "  Walk from " + from + " to " + to);
  }
  add_row(journey_list, arrive + "  Arrive at " + short_name(last["Destination"]["name"] | ""));
}

// Function: Asks ResRobot for journeys between the chosen stops and shows the one that arrives first (FR-14)
static void on_find_clicked(lv_event_t* e)
{
  LV_UNUSED(e);
  lv_obj_clean(journey_list);

  if (from_id == "" || to_id == "") {
    add_row(journey_list, "Search and choose a start and a destination stop first.");
    return;
  }
  add_row(journey_list, "Searching...");
  lv_obj_scroll_to_view(journey_list, LV_ANIM_OFF);
  lv_refr_now(NULL);

  String url = String("https://api.resrobot.se/v2.1/trip?format=json&numF=3&originId=") + from_id +
               "&destId=" + to_id + "&accessId=" + RESROBOT_API_KEY;

  // Only keep what is shown on the screen
  JsonDocument filter;
  JsonObject f = filter["Trip"][0]["LegList"]["Leg"][0].to<JsonObject>();
  f["type"] = true;
  f["name"] = true;
  f["Origin"]["name"] = true;
  f["Origin"]["time"] = true;
  f["Destination"]["name"] = true;
  f["Destination"]["time"] = true;
  f["Destination"]["date"] = true;

  JsonDocument trips;
  int code = get_json(url, trips, &filter);
  Serial.printf("Journey %s -> %s: HTTP %d, %d journeys found\n", from_id.c_str(), to_id.c_str(), code, (int)trips["Trip"].size());

  lv_obj_clean(journey_list);
  if (code != 200) {
    add_row(journey_list, "Journey search failed (HTTP " + String(code) + "). Check Wi-Fi and the ResRobot key.");
    return;
  }

  // Pick the journey that arrives first at the destination
  JsonObject best;
  String best_arrival = "";
  for (JsonObject trip : trips["Trip"].as<JsonArray>()) {
    JsonArray legs = trip["LegList"]["Leg"].as<JsonArray>();
    if (legs.size() == 0) continue;
    JsonObject last = legs[legs.size() - 1];
    String arrival = String(last["Destination"]["date"] | "") + " " + String(last["Destination"]["time"] | "");
    if (best.isNull() || arrival < best_arrival) {
      best = trip;
      best_arrival = arrival;
    }
  }

  if (best.isNull()) add_row(journey_list, "No journey found.");
  else               show_journey(best);
  lv_obj_scroll_to_view(journey_list, LV_ANIM_ON);   // scroll down so the journey is visible
}

// Function: Creates the four screens
static void create_ui()
{
  // Fullscreen Tileview
  tileview = lv_tileview_create(lv_scr_act());
  lv_obj_set_size(tileview, lv_disp_get_hor_res(NULL), lv_disp_get_ver_res(NULL));
  lv_obj_set_scrollbar_mode(tileview, LV_SCROLLBAR_MODE_OFF);

  // Add four horizontal tiles (swipe between them, FR-03, FR-12)
  t1 = lv_tileview_add_tile(tileview, 0, 0, LV_DIR_HOR);
  t2 = lv_tileview_add_tile(tileview, 1, 0, LV_DIR_HOR);
  t3 = lv_tileview_add_tile(tileview, 2, 0, LV_DIR_HOR);
  t4 = lv_tileview_add_tile(tileview, 3, 0, LV_DIR_HOR);

  // Tile #1: start screen (FR-01)
  {
    make_column(t1);
    lv_obj_set_flex_align(t1, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    t1_label = lv_label_create(t1);
    lv_label_set_text(t1_label, "Public Transport Info on ESP32");
    lv_obj_set_style_text_font(t1_label, &lv_font_montserrat_28, 0);
    apply_tile_colors(t1, t1_label, /*dark=*/true);

    lv_obj_t* info = add_label(t1, "", &lv_font_montserrat_20);
    lv_label_set_text_fmt(info, "%s  |  Group 12", FW_VERSION);

    add_label(t1, "Albert Rogo",        &lv_font_montserrat_20);
    add_label(t1, "Anton Ohlander",     &lv_font_montserrat_20);
    add_label(t1, "Felix Forsman",      &lv_font_montserrat_20);
    add_label(t1, "Jeremy Andersson",   &lv_font_montserrat_20);
    add_label(t1, "Paulius Galiauskas", &lv_font_montserrat_20);
  }

  // Tile #2: settings screen (FR-04, FR-05, FR-06)
  {
    make_column(t2);

    t2_label = lv_label_create(t2);
    lv_label_set_text(t2_label, "Settings");
    lv_obj_set_style_text_font(t2_label, &lv_font_montserrat_28, 0);
    apply_tile_colors(t2, t2_label, /*dark=*/true);

    // Tap to choose a saved stop or search for any stop; starts on the saved default (FR-05, FR-07)
    stop_btn = add_stop_button(t2, "Stop: ", stop_name);

    type_dropdown = lv_dropdown_create(t2);
    lv_dropdown_set_options(type_dropdown, TYPE_OPTIONS);
    lv_obj_set_width(type_dropdown, lv_pct(100));
    lv_dropdown_set_selected(type_dropdown, current_type);   // start on the saved default (FR-07)
    lv_obj_add_event_cb(type_dropdown, on_type_changed, LV_EVENT_VALUE_CHANGED, NULL);

    add_button(t2, "Show departures " LV_SYMBOL_RIGHT, on_show_clicked);

    // Save and reset the default settings (FR-07, FR-08)
    add_button(t2, LV_SYMBOL_SAVE " Save as default", on_save_clicked);
    add_button(t2, LV_SYMBOL_REFRESH " Reset to default", on_reset_clicked);
    // Manually refresh departure data
    add_button(t2, LV_SYMBOL_REFRESH " Refresh departures", on_refresh_clicked);
    settings_status = add_label(t2, "", &lv_font_montserrat_20);

    // Wi-Fi and live data status, updated every second (FR-11)
    wifi_label = add_row(t2, "Wi-Fi: ...");
    live_label = add_row(t2, "Live data: ...");
  }

  // Tile #3: departure screen (FR-02)
  {
    make_column(t3);

    t3_label = lv_label_create(t3);
    lv_obj_set_style_text_font(t3_label, &lv_font_montserrat_28, 0);
    apply_tile_colors(t3, t3_label, /*dark=*/true);

    add_button(t3, "Change stop", on_change_clicked);

    // Scrollable list of departures
    departure_list = add_list(t3);
    lv_obj_set_flex_grow(departure_list, 1);

    data_label = add_label(t3, "", &lv_font_montserrat_20);
  }

  // Tile #4: journey screen (FR-12, FR-13, FR-14)
  {
    make_column(t4);

    t4_label = lv_label_create(t4);
    lv_label_set_text(t4_label, "Journey");
    lv_obj_set_style_text_font(t4_label, &lv_font_montserrat_28, 0);
    apply_tile_colors(t4, t4_label, /*dark=*/true);

    // Tap to choose the start and destination stops in the stop picker (FR-13)
    from_btn = add_stop_button(t4, "From: ", "tap to choose");
    to_btn   = add_stop_button(t4, "To: ", "tap to choose");

    add_button(t4, LV_SYMBOL_GPS " Find journey", on_find_clicked);

    // List with the chosen journey; it grows with its rows and the screen scrolls (FR-14)
    journey_list = add_list(t4);
    lv_obj_set_height(journey_list, LV_SIZE_CONTENT);

    add_label(t4, "Data: Trafiklab.se (CC BY 4.0)", &lv_font_montserrat_16);   // NF-03

  }

  // Stop picker: a full-screen pop-up on the top layer, hidden until a stop button is tapped (FR-05, FR-13)
  {
    picker = lv_obj_create(lv_layer_top());
    lv_obj_set_size(picker, lv_pct(100), lv_pct(100));
    make_column(picker);
    lv_obj_set_style_bg_color(picker, lv_color_black(), 0);
    lv_obj_set_style_border_width(picker, 0, 0);
    lv_obj_set_style_radius(picker, 0, 0);
    lv_obj_add_flag(picker, LV_OBJ_FLAG_HIDDEN);

    add_button(picker, LV_SYMBOL_CLOSE " Close", on_close_clicked);

    picker_area = lv_textarea_create(picker);
    lv_textarea_set_one_line(picker_area, true);
    lv_textarea_set_placeholder_text(picker_area, "Search: tap to type a stop name");
    lv_obj_set_width(picker_area, lv_pct(100));
    lv_obj_add_event_cb(picker_area, on_search_clicked, LV_EVENT_CLICKED, NULL);

    // Saved stops or search results; fills the rest of the screen and scrolls
    result_list = add_list(picker);
    lv_obj_set_flex_grow(result_list, 1);

    // On-screen keyboard over the bottom of the picker, hidden until the search field is tapped
    keyboard = lv_keyboard_create(lv_layer_top());
    lv_obj_set_size(keyboard, lv_pct(100), lv_pct(45));
    lv_obj_align(keyboard, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_add_flag(keyboard, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_event_cb(keyboard, on_keyboard_done, LV_EVENT_READY, NULL);
    lv_obj_add_event_cb(keyboard, on_keyboard_done, LV_EVENT_CANCEL, NULL);
  }

  show_departures();

  // Update the Wi-Fi and live data status every second (FR-11)
  lv_timer_create(update_status, 1000, NULL);
  update_status(NULL);
}

// Function: Connects to Wi-Fi
static void connect_wifi()
{
  Serial.printf("Connecting to WiFi SSID: %s\n", WIFI_SSID);
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  const uint32_t start = millis();
  while (WiFi.status() != WL_CONNECTED && (millis() - start) < 15000) {
    delay(250);
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("WiFi connected.");
  } else {
    Serial.println("WiFi could not connect (timeout).");
  }
}

// Function: Asks Trafiklab for departures from one stop and prints them, as a start-up test (FR-02)
static void test_trafiklab(int stop)
{
  if (WiFi.status() != WL_CONNECTED) return;

  String url = String("https://realtime-api.trafiklab.se/v1/departures/") + STOP_IDS[stop] + "?key=" + TRAFIKLAB_API_KEY;

  JsonDocument data;
  int code = get_json(url, data);
  Serial.printf("Trafiklab %s: HTTP %d\n", STOPS[stop], code);   // 200 = OK, 400 = bad stop ID, 401 = bad key

  if (code == 200) {
    JsonArray deps = data["departures"].as<JsonArray>();
    Serial.printf("%d departures found\n", deps.size());

    // Print the first 5 departures
    int printed = 0;
    for (JsonObject dep : deps) {
      String time = dep["scheduled"] | "";
      const char* line = dep["route"]["designation"] | "";
      const char* dest = dep["route"]["direction"] | "";
      Serial.printf("  %s  %s  %s\n", time.substring(11, 16).c_str(), line, dest);
      if (++printed >= 5) break;
    }
  }
}
// Automatically refreshes live departures every 60 seconds
static void auto_refresh_cb(lv_timer_t* timer)
{
    LV_UNUSED(timer);

    // Only refresh if WiFi is connected
    if (WiFi.status() == WL_CONNECTED) {
        Serial.println("Automatic refresh...");

        load_live_departures();
        show_departures();
    }
}

// Must have function: Setup is run once on startup
void setup()
{
  Serial.begin(115200);
  delay(200);

  if (!amoled.begin()) {
    Serial.println("Failed to init LilyGO AMOLED.");
    while (true) delay(1000);
  }

  beginLvglHelper(amoled);   // init LVGL for this board

  load_defaults();           // start with the saved stop and transport type (FR-07)
  create_ui();
  lv_timer_handler();        // draw the start screen before waiting for WiFi
  connect_wifi();

  // Test every stop ID once (results in the serial monitor)
  for (int i = 0; i < STOP_COUNT; i++) test_trafiklab(i);

  // Show live departures for the saved (or first) stop (FR-02, FR-07)
  load_live_departures();
  show_departures();
  // Automatic refresh every 60 seconds
  lv_timer_create(auto_refresh_cb, 60000, NULL);
}

// Must have function: Loop runs continuously on device after setup
void loop()
{
  lv_timer_handler();
  delay(5);
}