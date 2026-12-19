import type { Env } from "./env";

function escapeHtml(value: string): string {
  return value.replace(/[&<>"']/g, (character) => {
    const entities: Record<string, string> = {
      "&": "&amp;",
      "<": "&lt;",
      ">": "&gt;",
      '"': "&quot;",
      "'": "&#39;",
    };
    return entities[character] ?? character;
  });
}

interface TransactionalEmail {
  to: string;
  subject: string;
  html: string;
  text: string;
}

export async function sendTransactionalEmail(
  env: Env,
  message: TransactionalEmail,
): Promise<void> {
  const safeHtml = message.html.replace(
    /href="([^"]+)"/g,
    (_match, url: string) => `href="${escapeHtml(url)}"`,
  );
  const response = await fetch("https://api.resend.com/emails", {
    method: "POST",
    headers: {
      Authorization: `Bearer ${env.RESEND_API_KEY}`,
      "Content-Type": "application/json",
    },
    body: JSON.stringify({
      from: env.RESEND_FROM,
      to: [message.to],
      subject: message.subject,
      html: safeHtml,
      text: message.text,
    }),
  });

  if (!response.ok) {
    // Do not log recipient addresses, tokens, or provider response bodies.
    console.error("Transactional email delivery failed", {
      status: response.status,
    });
    throw new Error("Email delivery is temporarily unavailable.");
  }
}
