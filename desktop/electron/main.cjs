const { app, BrowserWindow } = require('electron');
const path = require('node:path');

function createWindow() {
  const window = new BrowserWindow({
    width: 1100,
    height: 680,
    minWidth: 640,
    minHeight: 420,
    backgroundColor: '#07070f',
    autoHideMenuBar: true,
    webPreferences: {
      contextIsolation: true,
      nodeIntegration: false,
      sandbox: true,
    },
  });

  const gamePath = app.isPackaged
    ? path.join(process.resourcesPath, 'game', 'origins.html')
    : path.resolve(__dirname, '../../web/dist-standalone/origins.html');

  void window.loadFile(gamePath);
}

app.whenReady().then(() => {
  createWindow();
  app.on('activate', () => {
    if (BrowserWindow.getAllWindows().length === 0) createWindow();
  });
});

app.on('window-all-closed', () => {
  if (process.platform !== 'darwin') app.quit();
});
