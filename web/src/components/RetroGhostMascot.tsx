import { useEffect, useState } from 'react';

/**
 * A small ghost-shaped retro robot mascot for the collection landing page.
 * The inline SVG keeps the artwork crisp, theme-independent, and dependency-free.
 */
const SPECIAL_ANIMATIONS = ['happy', 'spin', 'glitch', 'sparkle', 'heart'] as const;

type MascotVariant = 'hero' | 'logo' | 'companion';

export default function RetroGhostMascot({
  variant = 'hero',
  animated = variant === 'hero',
}: {
  variant?: MascotVariant;
  animated?: boolean;
}) {
  const [specialAnimation, setSpecialAnimation] = useState(-1);

  useEffect(() => {
    if (!animated) return;

    const interval = window.setInterval(() => {
      setSpecialAnimation((current) => (current + 1) % SPECIAL_ANIMATIONS.length);
    }, 8000);

    return () => window.clearInterval(interval);
  }, [animated]);

  const specialClass =
    !animated || specialAnimation < 0
      ? ''
      : ` arcade-mascot--${SPECIAL_ANIMATIONS[specialAnimation]}`;

  return (
    <div
      className={`arcade-mascot arcade-mascot--${variant}${animated ? '' : ' arcade-mascot--static'}${specialClass}`}
      aria-hidden="true"
    >
      <div className="arcade-mascot-aura" />
      <div className="arcade-mascot-orbit arcade-mascot-orbit-one" />
      <div className="arcade-mascot-orbit arcade-mascot-orbit-two" />
      <svg
        className="arcade-mascot-art"
        viewBox="0 0 220 230"
        fill="none"
        xmlns="http://www.w3.org/2000/svg"
      >
        <defs>
          <linearGradient
            id="mascot-shell"
            x1="58"
            y1="28"
            x2="165"
            y2="196"
            gradientUnits="userSpaceOnUse"
          >
            <stop stopColor="#F8FAFC" />
            <stop offset=".48" stopColor="#CBD5E1" />
            <stop offset="1" stopColor="#64748B" />
          </linearGradient>
          <linearGradient
            id="mascot-face"
            x1="76"
            y1="75"
            x2="145"
            y2="139"
            gradientUnits="userSpaceOnUse"
          >
            <stop stopColor="#142638" />
            <stop offset="1" stopColor="#07131F" />
          </linearGradient>
          <linearGradient
            id="mascot-accent"
            x1="75"
            y1="155"
            x2="145"
            y2="185"
            gradientUnits="userSpaceOnUse"
          >
            <stop stopColor="#65F0A8" />
            <stop offset="1" stopColor="#38E8E0" />
          </linearGradient>
          <filter
            id="mascot-shadow"
            x="20"
            y="12"
            width="180"
            height="210"
            filterUnits="userSpaceOnUse"
          >
            <feGaussianBlur stdDeviation="7" />
          </filter>
        </defs>

        <ellipse
          cx="110"
          cy="202"
          rx="57"
          ry="10"
          fill="#020617"
          opacity=".32"
          filter="url(#mascot-shadow)"
        />
        <path d="M110 35V20" stroke="#A5F3FC" strokeWidth="5" strokeLinecap="round" />
        <circle
          className="arcade-mascot-antenna"
          cx="110"
          cy="16"
          r="8"
          fill="#38E8E0"
          stroke="#CFFAFE"
          strokeWidth="3"
        />
        <path
          d="M54 91C54 56 79 34 110 34C141 34 166 56 166 91V151C166 163 174 169 178 179C181 187 174 194 165 190L151 184C143 198 130 203 119 195C113 202 103 202 97 195C85 203 71 197 68 184L54 190C45 194 38 187 42 179C46 169 54 163 54 151V91Z"
          fill="url(#mascot-shell)"
          stroke="#F8FAFC"
          strokeWidth="3"
        />
        <path
          d="M61 91C61 62 82 43 110 43C138 43 159 62 159 91V145H61V91Z"
          fill="#E2E8F0"
          opacity=".38"
        />
        <rect
          x="69"
          y="76"
          width="82"
          height="67"
          rx="19"
          fill="#475569"
          stroke="#94A3B8"
          strokeWidth="3"
        />
        <rect x="75" y="82" width="70" height="55" rx="14" fill="url(#mascot-face)" />
        <path
          d="M86 96C90 91 98 91 102 96"
          stroke="#A5F3FC"
          strokeWidth="2"
          strokeLinecap="round"
          opacity=".45"
        />
        <g className="arcade-mascot-eyes">
          <ellipse cx="94" cy="108" rx="6" ry="8" fill="#65F0A8" />
          <ellipse cx="126" cy="108" rx="6" ry="8" fill="#65F0A8" />
          <circle cx="96" cy="105" r="2" fill="#ECFDF5" />
          <circle cx="128" cy="105" r="2" fill="#ECFDF5" />
        </g>
        <path
          className="arcade-mascot-mouth"
          d="M104 122C108 126 112 126 116 122"
          stroke="#38E8E0"
          strokeWidth="3"
          strokeLinecap="round"
        />
        <circle cx="54" cy="112" r="9" fill="#64748B" stroke="#CBD5E1" strokeWidth="3" />
        <circle cx="166" cy="112" r="9" fill="#64748B" stroke="#CBD5E1" strokeWidth="3" />
        <rect
          x="87"
          y="157"
          width="46"
          height="17"
          rx="8.5"
          fill="#334155"
          stroke="#94A3B8"
          strokeWidth="2"
        />
        <path
          d="M96 165.5H124"
          stroke="url(#mascot-accent)"
          strokeWidth="4"
          strokeLinecap="round"
        />
        <circle cx="110" cy="184" r="4" fill="#38E8E0" />
        <path d="M74 57L83 49" stroke="white" strokeWidth="3" strokeLinecap="round" opacity=".8" />
      </svg>
      <span className="arcade-mascot-spark arcade-mascot-spark-one">✦</span>
      <span className="arcade-mascot-spark arcade-mascot-spark-two">·</span>
      <span className="arcade-mascot-effect" />
    </div>
  );
}
