// Stands in for moonlight-7.exe: writes down what it was asked, and answers.
#include <cstdio>
#include <cstring>
#include <string>
int main(int count, char **v) {
  std::string folder = v[0];
  folder.erase(folder.find_last_of("\\/") + 1);
  if (FILE *f = std::fopen((folder + "asked.txt").c_str(), "ab")) {
    for (int i = 1; i < count; ++i) if (std::strlen(v[i]) != 64) std::fprintf(f, "%s%s", i > 1 ? " " : "", v[i]);
    std::fputs("\n", f);
    std::fclose(f);
  }
  const std::string what = count > 1 ? v[1] : "", how = count > 3 ? v[3] : "";
  if (what == "list-apps") std::puts("7\t\"Desktop\"\n42\t\"Ratchet \\u{26} \\\"Clank\\\"\"");
  if (how == "state") {
    std::puts("something else first");
    std::printf("{\"ok\":true,\"state\":{\"settings\":{\"pages\":[{\"id\":\"core.video-draw.xanderfrangos.scaler\",\"revision\":\"%064d\",\"settings\":["
                "{\"key\":\"upscaler\",\"kind\":\"choice\",\"default\":\"FSR1\"},{\"key\":\"fsr1_sharpness\",\"kind\":\"integer\",\"default\":20},"
                "{\"key\":\"temporal\",\"kind\":\"boolean\",\"default\":false},{\"key\":\"dithering\",\"kind\":\"choice\",\"default\":\"Off\"}],"
                "\"config\":{\"upscaler\":\"FSR1\",\"fsr1_sharpness\":20,\"temporal\":true,\"dithering\":\"Off\"},\"overridden\":[\"temporal\"]}]}}}\n", 5);
  }
  if (how == "save-settings") std::puts("{\"code\":\"ok\",\"ok\":true}");
}
