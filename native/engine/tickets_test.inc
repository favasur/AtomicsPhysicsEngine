// Storage, draft typing, and thumbnail reading for F1 tickets. Included by app.cpp.
std::string testTickets() {
  using namespace tickets;
  std::string log;
  char b[400];
  const std::wstring d = dir();
  const int id = nextId();
  const std::wstring shot = shotPath(id), text = textPath(id);
  snprintf(b, sizeof b, "ticket dir and next id %d %s\n", id, !d.empty() && id > 0 ? "ok" : "FAILED");
  log += b;

  Draft t;
  t.open = true;
  t.id = id;
  t.shot = shot;
  t.typeChar(L'H');
  t.typeChar(L'i');
  t.typeChar(L' ');
  t.typeChar(L't');
  t.typeChar(L'h');
  t.typeChar(L'e');
  t.typeChar(L'r');
  t.typeChar(L'e');
  t.typeChar(8);
  t.typeChar(L'e');
  const bool submitted = t.typeChar(13, true);
  log += submitted && t.body == "Hi there" && !t.open ? "draft typing and Ctrl+Enter submit ok\n"
                                                       : "draft typing and Ctrl+Enter submit FAILED\n";
  Draft cap;
  cap.open = true;
  for (int i = 0; i < 700; i++) cap.typeChar(L'x');
  log += cap.body.size() == 600 ? "draft body cap ok\n" : "draft body cap FAILED\n";
  Draft esc;
  esc.open = true;
  esc.typeChar(27);
  log += !esc.open ? "draft Esc closes ok\n" : "draft Esc closes FAILED\n";

  std::vector<uint8_t> pixels(16 * 8 * 4);
  for (int i = 0; i < 16 * 8; i++) pixels[4 * i] = (uint8_t)(i * 7), pixels[4 * i + 3] = 255;
  writePng(shot, pixels.data(), 16, 8);
  t.open = false;
  t.category = "Visual";
  const bool saved = save(t, "Sandbox seed=abc radius=6371000 quality=3 fps=60");
  const auto e = list();
  bool found = false;
  for (const auto& r : e)
    if (r.id == id && r.category == "Visual" && r.body == "Hi there" &&
        r.meta.find("Sandbox") != std::string::npos && r.shot == shot)
      found = true;
  log += saved && found ? "ticket save and list ok\n" : "ticket save and list FAILED\n";

  int w = 0, h = 0;
  std::vector<uint8_t> rgba;
  const bool read = readPng(shot, w, h, rgba);
  log += read && w == 16 && h == 8 && rgba.size() == 16 * 8 * 4 && rgba[0] == pixels[0] && rgba[3] == 255
             ? "ticket PNG read ok\n"
             : "ticket PNG read FAILED\n";
  FILE* foreign = platform::fopen(text, "wb");
  if (foreign) {
    const uint8_t junk[] = { 137, 80, 78, 71, 13, 10, 26, 10, 0, 1, 2, 3 };
    fwrite(junk, 1, sizeof junk, foreign);
    fclose(foreign);
  }
  log += !readPng(text, w, h, rgba) ? "foreign PNG rejected ok\n" : "foreign PNG rejected FAILED\n";
  platform::removeFile(text);
  platform::removeFile(shot);
  return log;
}
