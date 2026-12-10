import { lazy, Suspense, useEffect } from 'react';
import { Navigate, Route, Routes } from 'react-router-dom';
import { Capacitor } from '@capacitor/core';
import { App as CapacitorApp } from '@capacitor/app';
import ProtectedRoute from './auth/ProtectedRoute';
import Layout from './components/Layout';
import LoginPage from './pages/LoginPage';
import ResetPasswordPage from './pages/ResetPasswordPage';
import UpdatePrompt from './components/UpdatePrompt';

// The player (emulator session, audio, touch controls) is by far the heaviest screen:
// load the routes on demand so the login page does not pay for it.
const LibraryPage = lazy(() => import('./pages/LibraryPage'));
const PlayerPage = lazy(() => import('./pages/PlayerPage'));
const ControlsPage = lazy(() => import('./pages/ControlsPage'));

const isNative = Capacitor.isNativePlatform();

/**
 * Main application component.
 * @returns The main application component.
 */
export default function App() {
  useEffect(() => {
    if (!isNative) return;
    const listener = CapacitorApp.addListener('backButton', ({ canGoBack }) => {
      if (canGoBack) window.history.back();
      else void CapacitorApp.exitApp();
    });
    return () => {
      void listener.then((handle) => handle.remove());
    };
  }, []);

  return (
    <>
      {!isNative && <UpdatePrompt />}
      <Suspense
        fallback={<div role="status" aria-busy="true" className="min-h-screen bg-slate-950" />}
      >
        <Routes>
          <Route path="/login" element={<LoginPage />} />
          <Route path="/reset-password" element={<ResetPasswordPage />} />

          <Route element={<ProtectedRoute />}>
            <Route element={<Layout />}>
              <Route index element={<LibraryPage />} />
              <Route path="play/:gameId" element={<PlayerPage />} />
              <Route path="controls" element={<ControlsPage />} />
            </Route>
          </Route>

          <Route path="*" element={<Navigate to="/login" replace />} />
        </Routes>
      </Suspense>
    </>
  );
}
