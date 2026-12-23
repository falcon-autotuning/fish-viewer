import { app, BrowserWindow, ipcMain, dialog } from "electron";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { spawn } from "node:child_process";

const __filename = fileURLToPath(import.meta.url);
const __dirname = dirname(__filename);

let backendProcess = null;

function getBackendPath() {
  const executable =
    process.platform === "win32"
      ? "fish-backend.exe"
      : "fish-backend";

  if (app.isPackaged) {
    return join(process.resourcesPath, executable);
  }

  const installationDirectory =
    process.env.FISH_VIEWER_INSTALLATION_DIRECTORY;

  if (!installationDirectory) {
    throw new Error(
      "FISH_VIEWER_INSTALLATION_DIRECTORY is not set",
    );
  }

  return join(installationDirectory, executable);
}

function getFrontendPath() {
  return join(__dirname, "..", "frontend", "index.html");
}

function startBackend() {
  if (backendProcess) {
    return;
  }

  const backendPath = getBackendPath();

  console.log("Starting C++ backend:", backendPath);

  backendProcess = spawn(backendPath, [], {
    windowsHide: true,
    stdio: ["ignore", "pipe", "pipe"],
    env: {
      ...process.env,
      FISH_VIEWER_INSTALLATION_DIRECTORY:
        dirname(backendPath),
    },
  });

  backendProcess.stdout.on("data", (data) => {
    console.log(`[fish-backend] ${data}`);
  });

  backendProcess.stderr.on("data", (data) => {
    console.error(`[fish-backend] ${data}`);
  });

  backendProcess.on("error", (error) => {
    console.error("Failed to start backend:", error);
  });

  backendProcess.on("exit", (code, signal) => {
    console.log(
      `Backend exited: code=${code}, signal=${signal}`,
    );

    backendProcess = null;
  });
}

function stopBackend() {
  if (backendProcess) {
    backendProcess.kill();
    backendProcess = null;
  }
}

function createWindow() {
  const win = new BrowserWindow({
    width: 1000,
    height: 700,
    webPreferences: {
      preload: join(__dirname, "preload.cjs"),
      contextIsolation: true,
      nodeIntegration: false,
      sandbox: true,
    },
  });

  win.loadURL("http://127.0.0.1:5002/");
}

async function waitForBackend(
  timeoutMs = 10000,
  intervalMs = 100,
) {
  const deadline = Date.now() + timeoutMs;

  while (Date.now() < deadline) {
    try {
      const response = await fetch(
        "http://127.0.0.1:5002/api/health",
      );

      if (response.ok) {
        return;
      }
    } catch {
      // Backend has not started listening yet.
    }

    await new Promise((resolve) =>
      setTimeout(resolve, intervalMs),
    );
  }

  throw new Error(
    "Fish Viewer backend did not become ready",
  );
}

app.whenReady().then(async () => {
  try {
    startBackend();

    await waitForBackend();

    createWindow();
  } catch (error) {
    console.error(
      "Failed to start Fish Viewer:",
      error,
    );

    dialog.showErrorBox(
      "Fish Viewer Startup Error",
      String(error),
    );

    app.quit();
  }
});

ipcMain.handle("dialog:openFile", async () => {
  return dialog.showOpenDialog({
    properties: ["openDirectory"],
  });
});

app.on("before-quit", () => {
  stopBackend();
});

app.on("window-all-closed", () => {
  if (process.platform !== "darwin") {
    app.quit();
  }
});

app.on("activate", () => {
  if (BrowserWindow.getAllWindows().length === 0) {
    createWindow();
  }
});
