import { readFileSync, writeFileSync } from "node:fs";
import { applyOverlay } from "@/i18n/overlay";
import { LESSON_TEXT } from "@/content/text-policies";
import { introLessons } from "@/content/lessons/intro";
import { displayLessons } from "@/content/lessons/display";
import { wifiLessons } from "@/content/lessons/wifi";
import { rfidLessons } from "@/content/lessons/rfid";
import { bleLessons } from "@/content/lessons/ble";
import { soundLessons } from "@/content/lessons/sound";
import { TRACKS } from "@/content/tracks";

const SRC = "/src";
const tracks: Record<string, readonly unknown[]> = {
  intro: introLessons, display: displayLessons, wifi: wifiLessons,
  rfid: rfidLessons, ble: bleLessons, sound: soundLessons,
};
const out: Record<string, unknown> = {};
for (const [id, lessons] of Object.entries(tracks)) {
  const overlay = JSON.parse(readFileSync(`${SRC}/locales/fr/content/lessons/${id}.json`, "utf8"));
  out[id] = applyOverlay(lessons, overlay, LESSON_TEXT);
}
writeFileSync("/out/courses-src.json", JSON.stringify({ tracks: TRACKS, lessons: out }, null, 1));
console.log("ok", Object.entries(out).map(([k, v]) => `${k}:${(v as unknown[]).length}`).join(" "));
