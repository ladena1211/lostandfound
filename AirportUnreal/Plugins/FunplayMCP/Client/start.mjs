import { readFileSync } from "node:fs";
import { env } from "node:process";

const settingsPath = new URL("../../../Saved/FunplayMCP/funplay_mcp_settings.json", import.meta.url);
let settings;
try {
  settings = JSON.parse(readFileSync(settingsPath, "utf8"));
} catch {
  throw new Error("Open AbandonedAirport in Unreal Editor to start Funplay MCP.");
}

const { server_port: port, auth_token: token } = settings;
if (settings.server_enabled !== true || !Number.isInteger(port) || port < 1 || port > 65535 || !/^[a-f0-9]{64}$/i.test(token)) {
  throw new Error("AbandonedAirport's Funplay MCP settings are invalid or the server is turned off.");
}

env.FUNPLAY_UNREAL_MCP_URL = `http://127.0.0.1:${port}/`;
env.FUNPLAY_UNREAL_MCP_TOKEN = token;
await import("./funplay-unreal-mcp.mjs");
