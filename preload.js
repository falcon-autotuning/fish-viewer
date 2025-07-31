const { contextBridge, ipcRenderer } = require("electron");

contextBridge.exposeInMainWorld("electron", {
  openFile: async () => {
    const result = await ipcRenderer.invoke("dialog:openFile");
    return result;
  },
});
