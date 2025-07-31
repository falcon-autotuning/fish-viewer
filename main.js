import { app, BrowserWindow, ipcMain, dialog } from "electron";
import path from "path";
import { execFile } from "child_process";
const __dirname = path.resolve(); // Add this line to define __dirname

function createWindow() {
  const win = new BrowserWindow({
    width: 800,
    height: 600,
    webPreferences: {
      preload: path.join(__dirname, "preload.js"), // Use a preload script
      contextIsolation: true, // Enable context isolation
      enableRemoteModule: false, // Disable remote module
      nodeIntegration: false,
    },
  });
  win.loadFile("src/fish_viewer/templates/index.html");
  let backend;
  backend = path.join(process.cwd(), "dist/app");
  execFile(backend, { windowsHide: true }, (err, stdout, stderr) => {
    if (err) {
      console.error("Error executing file:", err);
      return;
    }
    if (stdout) {
      console.log(stdout);
    }
    if (stderr) {
      console.error("stderr:", stderr);
    }
  });
}
app.whenReady().then(createWindow);
// Handle dialog requests
ipcMain.handle("dialog:openFile", async () => {
  const result = await dialog.showOpenDialog({
    properties: ["openFile"],
  });
  return result;
});
app.on("window-all-closed", () => {
  if (process.platform !== "darwin") {
    app.quit();
  }
  execFile("taskkill /f /t /im app", (err, stdout, stderr) => {
    if (err) {
      console.error("Error killing app:", err);
      return;
    }
    console.log(`stdout: ${stdout}`);
    console.log(`stderr: ${stderr}`);
  });
});
app.on("activate", () => {
  if (BrowserWindow.getAllWindows().length === 0) {
    createWindow();
  }
});
