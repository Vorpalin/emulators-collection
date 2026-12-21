import { lazy, Suspense, useEffect } from 'react';
import { Navigate, Route, Routes } from 'react-router-dom';
import { Capacitor } from '@capacitor/core';
import { App as CapacitorApp } from '@capacitor/app';
import ProtectedRoute from './auth/ProtectedRoute';
import Layout from './components/Layout';
import UpdatePrompt from './components/UpdatePrompt';
import { GUEST_MODE } from './lib/config';

const LoginPage = lazy(() => import('./pages/LoginPage'));
const LibraryPage = lazy(() => import('./pages/LibraryPage'));
const PlayerPage = lazy(() => import('./pages/PlayerPage'));
const ControlsPage = lazy(() => import('./pages/ControlsPage'));
const OAuthConsentPage = lazy(() => import('./pages/OAuthConsentPage'));

const isNative = Capacitor.isNativePlatform();
const entryRoute = GUEST_MODE ? '/' : '/login';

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
          <Route path="/login" element={GUEST_MODE ? <Navigate to="/" replace /> : <LoginPage />} />
          <Route
            path="/oauth/consent"
            element={GUEST_MODE ? <Navigate to="/" replace /> : <OAuthConsentPage />}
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
