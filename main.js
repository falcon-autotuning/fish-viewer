import { app, BrowserWindow, ipcMain, dialog } from "electron";
import { dirname, join } from "path";
import { fileURLToPath } from "url";
import { execFile } from "child_process";
const __filename = fileURLToPath(import.meta.url);
const __dirname = dirname(__filename);

function createWindow() {
  console.log("Creating a application window");
  const win = new BrowserWindow({
    width: 800,
    height: 600,
    webPreferences: {
      preload: join(__dirname, "preload.js"), // Use a preload script
      contextIsolation: true, // Enable context isolation
      enableRemoteModule: false, // Disable remote module
      nodeIntegration: false,
    },
  });

  win.loadFile("src/fish_viewer/templates/index.html");
  let backend;
  console.log(
    "The directory for the python backend is located at:",
    process.env.FISH_VIEWER_INSTALLATION_DIRECTORY,
  );
  backend = join(process.env.FISH_VIEWER_INSTALLATION_DIRECTORY, "/fish-backend");
  console.log("The application for the python backend is located at:", backend);
  const flaskProcess = execFile(
    backend,
    { windowsHide: true },
    (err, stdout, stderr) => {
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
    },
  );
  // Optionally, listen to the output streams
  flaskProcess.stdout.on("data", (data) => {
    console.log(`Flask stdout: ${data}`);
  });

  flaskProcess.stderr.on("data", (data) => {
    console.error(`Flask stderr: ${data}`);
  });
}
app.whenReady().then(createWindow);
// Handle dialog requests
ipcMain.handle("dialog:openFile", async () => {
  const result = await dialog.showOpenDialog({
    properties: ["openDirectory"],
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
