#pragma once

// ============================================================
//  <nova/Ai.hpp> — poora AI module ek include me
//
//      #include <nova/Ai.hpp>
//
//  ---- LLM client ----
//      nova::Ai::AiConfig cfg;
//      cfg.apiKey = "sk-...";
//      cfg.model = "gpt-4o-mini";
//      nova::Ai::AiClient ai(cfg);
//      nova::Ai::ChatResponse res = ai.chat("2+2?");
//
//  ---- Media clients ----
//      nova::Ai::EmbeddingsClient emb(cfg);
//      nova::Ai::SpeechClient speech(cfg);
//      nova::Ai::ImageGenClient image(cfg);
//      nova::Ai::ModerationClient mod(cfg);
//
//  ---- Local ML ----
//      nova::Ai::Tensor t = nova::Ai::Tensor::zeros({2, 3});
//      nova::Ai::BpeTokenizer tok;  tok.train("corpus text");
//      nova::Ai::VectorStore store;
//
//  Koi bhi provider ho (OpenAI / Anthropic / Gemini), sab isi module se.
// ============================================================

// ---- core ----
#include <nova/Ai/AiError.hpp>
#include <nova/Ai/Types.hpp>
#include <nova/Ai/Provider.hpp>
#include <nova/Ai/Sse.hpp>
#include <nova/Ai/Stream.hpp>
#include <nova/Ai/Transport.hpp>
#include <nova/Ai/Client.hpp>
#include <nova/Ai/PromptTemplate.hpp>
#include <nova/Ai/Conversation.hpp>

// ---- agent framework + MCP ----
#include <nova/Ai/Agent.hpp>
#include <nova/Ai/Mcp.hpp>

// ---- media / data API clients ----
#include <nova/Ai/Embeddings.hpp>
#include <nova/Ai/Speech.hpp>
#include <nova/Ai/ImageGen.hpp>
#include <nova/Ai/Moderation.hpp>

// ---- local AI / ML ----
#include <nova/Ai/Tensor.hpp>
#include <nova/Ai/Matrix.hpp>
#include <nova/Ai/Tokenizer.hpp>
#include <nova/Ai/VectorStore.hpp>
#include <nova/Ai/Rag.hpp>
#include <nova/Ai/Dataset.hpp>
#include <nova/Ai/NeuralNet.hpp>
#include <nova/Ai/OnnxRuntime.hpp>
