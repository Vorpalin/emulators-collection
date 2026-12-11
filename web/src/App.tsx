import { lazy, Suspense, useEffect } from 'react';
import { Navigate, Route, Routes } from 'react-router-dom';
import { Capacitor } from '@capacitor/core';
import { App as CapacitorApp } from '@capacitor/app';
import ProtectedRoute from './auth/ProtectedRoute';
import Layout from './components/Layout';
import LoginPage from './pages/LoginPage';
import ResetPasswordPage from './pages/ResetPasswordPage';
import UpdatePrompt from './components/UpdatePrompt';
import { GUEST_MODE } from './lib/config';

// The player (emulator session, audio, touch controls) is by far the heaviest screen:
// load the routes on demand so the login page does not pay for it.
const LibraryPage = lazy(() => import('./pages/LibraryPage'));
const PlayerPage = lazy(() => import('./pages/PlayerPage'));
const ControlsPage = lazy(() => import('./pages/ControlsPage'));

const isNative = Capacitor.isNativePlatform();

/** Where unknown URLs land: the library when no login exists, the login page otherwise. */
const entryRoute = GUEST_MODE ? '/' : '/login';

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
          <Route
            path="/login"
            element={GUEST_MODE ? <Navigate to="/" replace /> : <LoginPage />}
          />
          <Route
            path="/reset-password"
            element={GUEST_MODE ? <Navigate to="/" replace /> : <ResetPasswordPage />}
          />

          <Route element={<ProtectedRoute />}>
            <Route element={<Layout />}>
              <Route index element={<LibraryPage />} />
              <Route path="play/:gameId" element={<PlayerPage />} />
              <Route path="controls" element={<ControlsPage />} />
            </Route>
          </Route>

          <Route path="*" element={<Navigate to={entryRoute} replace />} />
        </Routes>
      </Suspense>
    </>
  );
}
