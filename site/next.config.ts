import type { NextConfig } from "next";

const nextConfig: NextConfig = {
  // Links antigos do site estático.
  async redirects() {
    return [
      { source: "/index.html", destination: "/", permanent: true },
      {
        source: "/jogo.html",
        has: [{ type: "query", key: "id", value: "(?<id>.*)" }],
        destination: "/jogos/:id",
        permanent: true
      }
    ];
  }
};

export default nextConfig;
