import { useEffect, useState } from 'react';
import './RetroGhostMascot.css';

type MascotVariant = 'hero' | 'logo' | 'companion';
type MascotScene = 'gaming' | 'promenade' | 'glitch' | 'sleep' | 'archaeologist' | 'dance';

const SCENES: MascotScene[] = ['gaming', 'promenade', 'glitch', 'sleep', 'archaeologist', 'dance'];
const SCENE_DURATIONS: Record<MascotScene, number> = {
  gaming: 16000,
  promenade: 16000,
  glitch: 14000,
  sleep: 18000,
  archaeologist: 18000,
  dance: 14000,
};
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
  const [scene, setScene] = useState<MascotScene>('gaming');
  const sceneAnimated = animated && variant !== 'logo';

  useEffect(() => {
    if (!sceneAnimated) {
      return;
    }

    const sceneTimer = window.setTimeout(() => {
      setScene((current) => SCENES[(SCENES.indexOf(current) + 1) % SCENES.length]);
    }, SCENE_DURATIONS[scene]);

    return () => window.clearTimeout(sceneTimer);
  }, [scene, sceneAnimated]);

  return (
    <div
      className={`arcade-mascot arcade-mascot--${variant}${
        animated ? '' : ' arcade-mascot--static'
      } arcade-mascot-scene--${scene}`}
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
          <g className="arcade-mascot-tv" aria-hidden="true">
            <rect
              x="3"
              y="75"
              width="57"
              height="48"
              rx="7"
              fill="#26384B"
              stroke="#A5F3FC"
              strokeWidth="3"
            />
            <rect x="9" y="81" width="45" height="34" rx="3" fill="#07131F" />
            <path
              d="M17 105L25 94L33 101L40 88L48 105"
              stroke="#65F0A8"
              strokeWidth="2.5"
              fill="none"
            />
            <path
              d="M23 124L19 132M43 124L47 132"
              stroke="#94A3B8"
              strokeWidth="3"
              strokeLinecap="round"
            />
          </g>
          <g className="arcade-mascot-headset" aria-hidden="true">
            <path
              d="M54 112C45 70 68 31 110 31C152 31 175 70 166 112"
              stroke="#38E8E0"
              strokeWidth="8"
              fill="none"
              strokeLinecap="round"
            />
            <rect
              x="43"
              y="96"
              width="22"
              height="33"
              rx="8"
              fill="#1E293B"
              stroke="#A5F3FC"
              strokeWidth="3"
            />
            <rect
              x="47"
              y="101"
              width="14"
              height="23"
              rx="5"
              fill="#334155"
              stroke="#38E8E0"
              strokeWidth="1.5"
            />
            <rect
              x="155"
              y="96"
              width="22"
              height="33"
              rx="8"
              fill="#1E293B"
              stroke="#A5F3FC"
              strokeWidth="3"
            />
            <rect
              x="159"
              y="101"
              width="14"
              height="23"
              rx="5"
              fill="#334155"
              stroke="#38E8E0"
              strokeWidth="1.5"
            />
            <path
              d="M166 128C166 137 157 140 146 140"
              stroke="#38E8E0"
              strokeWidth="3"
              fill="none"
              strokeLinecap="round"
            />
            <circle cx="144" cy="140" r="3" fill="#A5F3FC" />
          </g>
          <g className="arcade-mascot-firefly" aria-hidden="true">
            <circle cx="26" cy="76" r="8" fill="#FDE68A" opacity=".35" />
            <circle cx="26" cy="76" r="3.5" fill="#FACC15" />
            <path
              d="M26 65V59M15 76H9M37 76H43M18 68L14 64M34 68L38 64"
              stroke="#FDE68A"
              strokeWidth="2"
              strokeLinecap="round"
            />
          </g>
          <g className="arcade-mascot-pajamas" aria-hidden="true">
            <path
              d="M66 145Q110 157 154 145L160 184Q110 199 60 184Z"
              fill="#6474B9"
              stroke="#C7D2FE"
              strokeWidth="3"
            />
            <path d="M95 158L110 171L125 158" stroke="#E0E7FF" strokeWidth="3" fill="none" />
            <circle cx="110" cy="179" r="3" fill="#FDE68A" />
          </g>
          <g className="arcade-mascot-bed" aria-hidden="true">
            <rect
              x="19"
              y="160"
              width="182"
              height="37"
              rx="12"
              fill="#334155"
              stroke="#A5F3FC"
              strokeWidth="3"
            />
            <rect x="29" y="151" width="57" height="24" rx="9" fill="#C7D2FE" />
            <path
              d="M18 194V207M202 194V207"
              stroke="#94A3B8"
              strokeWidth="6"
              strokeLinecap="round"
            />
            <path d="M83 171H189V193H83Z" fill="#6474B9" opacity=".95" />
            <path d="M96 177Q112 166 130 177" stroke="#C7D2FE" strokeWidth="2" fill="none" />
          </g>
          <g className="arcade-mascot-relic" aria-hidden="true">
            <path d="M18 153L29 132L40 153Z" fill="#FACC15" stroke="#FEF3C7" strokeWidth="2" />
            <rect
              x="14"
              y="153"
              width="30"
              height="23"
              rx="4"
              fill="#8B5E34"
              stroke="#FDE68A"
              strokeWidth="2"
            />
            <rect x="20" y="158" width="18" height="13" rx="2" fill="#25364A" />
            <path d="M25 164H33M29 160V168" stroke="#65F0A8" strokeWidth="2" />
          </g>
          <g className="arcade-mascot-disco" aria-hidden="true">
            <circle cx="110" cy="18" r="12" fill="#A78BFA" opacity=".8" />
            <path
              d="M110 3V-3M95 18H89M125 18H131M99 7L94 2M121 7L126 2"
              stroke="#FDE68A"
              strokeWidth="3"
              strokeLinecap="round"
            />
          </g>
          <g className="arcade-mascot-chef-hat" aria-hidden="true">
            <path
              d="M82 48C72 44 74 31 84 29C85 17 100 15 106 26C114 14 130 21 128 32C141 34 140 48 129 51Z"
              fill="#F8FAFC"
              stroke="#94A3B8"
              strokeWidth="3"
            />
            <path d="M79 48H133V57H79Z" fill="#E2E8F0" stroke="#94A3B8" strokeWidth="3" />
          </g>
          <g className="arcade-mascot-pan" aria-hidden="true">
            <ellipse
              cx="110"
              cy="160"
              rx="43"
              ry="13"
              fill="#475569"
              stroke="#CBD5E1"
              strokeWidth="4"
            />
            <path d="M148 157L177 148" stroke="#94A3B8" strokeWidth="8" strokeLinecap="round" />
            <path d="M78 157Q110 177 142 157" stroke="#1E293B" strokeWidth="3" fill="none" />
            <path
              d="M92 146Q84 134 94 126M110 144Q101 130 112 119M127 145Q119 133 130 125"
              stroke="#F8FAFC"
              strokeWidth="3"
              strokeLinecap="round"
              fill="none"
            />
          </g>
          <g className="arcade-mascot-magic-hat" aria-hidden="true">
            <path
              d="M79 54L92 19Q110 4 128 19L141 54Z"
              fill="#312E81"
              stroke="#A78BFA"
              strokeWidth="3"
            />
            <path
              d="M72 54Q110 45 148 54L145 63H75Z"
              fill="#4C1D95"
              stroke="#C4B5FD"
              strokeWidth="3"
            />
            <path
              d="M108 24L112 34L123 35L114 42L117 52L108 46L99 52L102 42L93 35L104 34Z"
              fill="#FDE68A"
            />
          </g>
          <g className="arcade-mascot-wand" aria-hidden="true">
            <path d="M45 163L82 126" stroke="#E2E8F0" strokeWidth="6" strokeLinecap="round" />
            <path d="M81 126L84 116L88 125L98 128L88 132L84 142L80 132L70 128Z" fill="#FDE68A" />
            <path
              d="M40 145L35 138M56 126L53 117M30 166L20 165"
              stroke="#C4B5FD"
              strokeWidth="3"
              strokeLinecap="round"
            />
          </g>
          <g className="arcade-mascot-rabbit" aria-hidden="true">
            <ellipse
              cx="183"
              cy="167"
              rx="12"
              ry="10"
              fill="#F8FAFC"
              stroke="#CBD5E1"
              strokeWidth="2"
            />
            <circle cx="181" cy="154" r="9" fill="#F8FAFC" stroke="#CBD5E1" strokeWidth="2" />
            <ellipse
              cx="176"
              cy="140"
              rx="4"
              ry="13"
              fill="#F8FAFC"
              stroke="#CBD5E1"
              strokeWidth="2"
              transform="rotate(-12 176 140)"
            />
            <ellipse
              cx="186"
              cy="139"
              rx="4"
              ry="13"
              fill="#F8FAFC"
              stroke="#CBD5E1"
              strokeWidth="2"
              transform="rotate(12 186 139)"
            />
            <circle cx="184" cy="153" r="2" fill="#334155" />
            <circle cx="189" cy="158" r="2" fill="#FB7185" />
          </g>
        </svg>
      </div>
      <span className="arcade-mascot-spark arcade-mascot-spark-one">✦</span>
      <span className="arcade-mascot-spark arcade-mascot-spark-two">·</span>
      <span className="arcade-mascot-effect" />
    </div>
  );
}
