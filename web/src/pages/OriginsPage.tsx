import { Link } from 'react-router-dom';
import { ArrowLeft, Maximize2 } from 'lucide-react';

export default function OriginsPage() {
  const gameUrl = `${import.meta.env.BASE_URL}origins.html`;

  return (
    <section className="mx-auto w-full max-w-6xl space-y-5">
      <div className="flex flex-wrap items-center justify-between gap-3">
        <Link
          to="/"
          className="inline-flex min-h-10 items-center gap-2 rounded-xl border border-slate-700 px-3 py-2 text-sm text-slate-300 transition hover:border-cyan-400/50 hover:text-white focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-cyan-400"
        >
          <ArrowLeft className="h-4 w-4" aria-hidden="true" />
          Back to library
        </Link>
        <a
          href={gameUrl}
          target="_blank"
          rel="noopener noreferrer"
          className="inline-flex min-h-10 items-center gap-2 rounded-xl border border-cyan-400/30 bg-cyan-400/10 px-3 py-2 text-sm font-medium text-cyan-200 transition hover:bg-cyan-400/20 focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-cyan-400"
        >
          <Maximize2 className="h-4 w-4" aria-hidden="true" />
          Open standalone
        </a>
      </div>

      <div className="overflow-hidden rounded-2xl border border-cyan-400/20 bg-[#07070f] shadow-2xl shadow-cyan-950/20">
        <iframe
          title="PortalByte Origins game"
          src={gameUrl}
          className="block aspect-video w-full border-0"
          allow="autoplay; gamepad"
        />
      </div>
      <p className="text-center text-sm text-slate-400">
        Move with A/D or the arrow keys · Jump with Space · Switch world with E · Pause with Escape
      </p>
    </section>
  );
}
