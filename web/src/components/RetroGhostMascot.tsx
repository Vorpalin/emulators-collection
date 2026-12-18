import { useEffect, useState } from 'react';
import './RetroGhostMascot.css';

type MascotVariant = 'hero' | 'logo' | 'companion';
type MascotScene = 'wander' | 'play' | 'explore' | 'dance' | 'rest';

const SCENES: MascotScene[] = ['wander', 'play', 'explore', 'dance', 'rest'];
const SCENE_DURATIONS: Record<MascotScene, number> = {
  wander: 11000,
  play: 12500,
  explore: 10500,
  dance: 9000,
  rest: 10000,
};
const SCENE_FADE_DURATION = 180;
/**
 * A small ghost-shaped retro robot mascot.
 * The hero/companion variants play longer, story-like animation scenes;
 * the logo remains compact and keeps its subtle legacy motion.
 */
export default function RetroGhostMascot({
  variant = 'hero',
  animated = variant === 'hero',
}: {
  variant?: MascotVariant;
  animated?: boolean;
}) {
  const [scene, setScene] = useState<MascotScene>('wander');
  const [isTransitioning, setIsTransitioning] = useState(false);
  const sceneAnimated = animated && variant !== 'logo';

  useEffect(() => {
    if (!sceneAnimated) {
      setIsTransitioning(false);
      return;
    }

    let sceneTimer: number | undefined;
    const transitionTimer = window.setTimeout(() => {
      setIsTransitioning(true);
      sceneTimer = window.setTimeout(() => {
        setScene((current) => SCENES[(SCENES.indexOf(current) + 1) % SCENES.length]);
        setIsTransitioning(false);
      }, SCENE_FADE_DURATION);
    }, SCENE_DURATIONS[scene] - SCENE_FADE_DURATION);

    return () => {
      window.clearTimeout(transitionTimer);
      if (sceneTimer !== undefined) window.clearTimeout(sceneTimer);
    };
  }, [scene, sceneAnimated]);

  return (
    <div
      className={`arcade-mascot arcade-mascot--${variant}${
        animated ? '' : ' arcade-mascot--static'
      } arcade-mascot-scene--${scene}${isTransitioning ? ' arcade-mascot--transitioning' : ''}`}
      aria-hidden="true"
    >
      <div className="arcade-mascot-aura" />
      <div className="arcade-mascot-orbit arcade-mascot-orbit-one" />
      <div className="arcade-mascot-orbit arcade-mascot-orbit-two" />
      <div className="arcade-mascot-stage">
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
            className="arcade-mascot-ground-shadow"
            cx="110"
            cy="202"
            rx="57"
            ry="10"
            fill="#020617"
            opacity=".32"
            filter="url(#mascot-shadow)"
          />
          <g className="arcade-mascot-antenna-group">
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
          </g>

          <g className="arcade-mascot-left-arm">
            <path
              d="M64 126C51 131 43 143 39 155"
              stroke="#94A3B8"
              strokeWidth="12"
              strokeLinecap="round"
            />
            <circle cx="38" cy="158" r="8" fill="#CBD5E1" stroke="#64748B" strokeWidth="2" />
          </g>
          <g className="arcade-mascot-right-arm">
            <path
              d="M156 126C169 131 177 143 181 155"
              stroke="#94A3B8"
              strokeWidth="12"
              strokeLinecap="round"
            />
            <circle cx="182" cy="158" r="8" fill="#CBD5E1" stroke="#64748B" strokeWidth="2" />
          </g>

          <g className="arcade-mascot-legs">
            <path
              className="arcade-mascot-leg arcade-mascot-leg-left"
              d="M86 183L79 199"
              stroke="#94A3B8"
              strokeWidth="11"
              strokeLinecap="round"
            />
            <path
              className="arcade-mascot-leg arcade-mascot-leg-right"
              d="M134 183L141 199"
              stroke="#94A3B8"
              strokeWidth="11"
              strokeLinecap="round"
            />
            <ellipse cx="74" cy="202" rx="13" ry="6" fill="#CBD5E1" />
            <ellipse cx="146" cy="202" rx="13" ry="6" fill="#CBD5E1" />
          </g>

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
          <g className="arcade-mascot-brows">
            <path className="arcade-mascot-brow arcade-mascot-brow-left" d="M85 96Q94 91 103 96" />
            <path
              className="arcade-mascot-brow arcade-mascot-brow-right"
              d="M117 96Q126 91 135 96"
            />
          </g>
          <g className="arcade-mascot-eyes">
            <g className="arcade-mascot-eyes-open">
              <ellipse cx="94" cy="108" rx="6" ry="8" fill="#65F0A8" />
              <ellipse cx="126" cy="108" rx="6" ry="8" fill="#65F0A8" />
              <circle cx="96" cy="105" r="2" fill="#ECFDF5" />
              <circle cx="128" cy="105" r="2" fill="#ECFDF5" />
            </g>
            <path
              className="arcade-mascot-eyes-happy"
              d="M86 109Q94 101 102 109M118 109Q126 101 134 109"
            />
            <path className="arcade-mascot-eyes-sleep" d="M86 109H102M118 109H134" />
            <g className="arcade-mascot-eyes-surprised">
              <ellipse cx="94" cy="108" rx="7" ry="10" />
              <ellipse cx="126" cy="108" rx="7" ry="10" />
              <circle cx="94" cy="108" r="2.5" />
              <circle cx="126" cy="108" r="2.5" />
            </g>
          </g>
          <g className="arcade-mascot-cheeks">
            <ellipse cx="81" cy="119" rx="6" ry="3" />
            <ellipse cx="139" cy="119" rx="6" ry="3" />
          </g>
          <g className="arcade-mascot-mouths">
            <path
              className="arcade-mascot-mouth arcade-mascot-mouth-smile"
              d="M103 122Q110 130 117 122"
            />
            <path
              className="arcade-mascot-mouth arcade-mascot-mouth-open"
              d="M104 121Q110 119 116 121Q116 132 110 132Q104 132 104 121Z"
            />
            <path className="arcade-mascot-mouth arcade-mascot-mouth-focus" d="M104 124H116" />
            <path
              className="arcade-mascot-mouth arcade-mascot-mouth-sleep"
              d="M105 124Q110 126 115 124"
            />
          </g>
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
          <path
            d="M74 57L83 49"
            stroke="white"
            strokeWidth="3"
            strokeLinecap="round"
            opacity=".8"
          />

          <g className="arcade-mascot-console">
            <rect
              x="73"
              y="137"
              width="74"
              height="43"
              rx="7"
              fill="#25364A"
              stroke="#A5F3FC"
              strokeWidth="3"
            />
            <rect x="81" y="143" width="58" height="29" rx="3" fill="#07131F" />
            <path
              d="M91 153H103M97 147V159"
              stroke="#65F0A8"
              strokeWidth="3"
              strokeLinecap="round"
            />
            <circle cx="122" cy="153" r="3" fill="#FB7185" />
            <circle cx="130" cy="161" r="3" fill="#38E8E0" />
          </g>
          <g className="arcade-mascot-discovery">
            <path d="M183 70L187 80L198 84L187 88L183 99L179 88L168 84L179 80Z" fill="#FACC15" />
            <circle cx="174" cy="58" r="3" fill="#65F0A8" />
          </g>
        </svg>
      </div>
      <span className="arcade-mascot-spark arcade-mascot-spark-one">✦</span>
      <span className="arcade-mascot-spark arcade-mascot-spark-two">·</span>
      <span className="arcade-mascot-effect" />
    </div>
  );
}
