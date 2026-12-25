/**************************************************************************/
/*  test_audio_server.cpp                                                 */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             GODOT ENGINE                               */
/*                        https://godotengine.org                         */
/**************************************************************************/
/* Copyright (c) 2014-present Godot Engine contributors (see AUTHORS.md). */
/* Copyright (c) 2007-2014 Juan Linietsky, Ariel Manzur.                  */
/*                                                                        */
/* Permission is hereby granted, free of charge, to any person obtaining  */
/* a copy of this software and associated documentation files (the        */
/* "Software"), to deal in the Software without restriction, including    */
/* without limitation the rights to use, copy, modify, merge, publish,    */
/* distribute, sublicense, and/or sell copies of the Software, and to     */
/* permit persons to whom the Software is furnished to do so, subject to  */
/* the following conditions:                                              */
/*                                                                        */
/* The above copyright notice and this permission notice shall be         */
/* included in all copies or substantial portions of the Software.        */
/*                                                                        */
/* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,        */
/* EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF     */
/* MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. */
/* IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY   */
/* CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,   */
/* TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE      */
/* SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.                 */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_audio_server)

#include "core/os/thread.h"
#include "scene/resources/audio/audio_stream.h"
#include "servers/audio/audio_driver_dummy.h"
#include "servers/audio/audio_server.h"

#include <atomic>

namespace TestAudioServer {

class TestSilentPlayback : public AudioStreamPlayback {
	bool playing = false;

public:
	virtual void start(double p_from_pos = 0.0) override { playing = true; }
	virtual void stop() override { playing = false; }
	virtual bool is_playing() const override { return playing; }
	virtual double get_playback_position() const override { return 0.0; }
	virtual int mix(AudioFrame *p_buffer, float p_rate_scale, int p_frames) override {
		for (int i = 0; i < p_frames; i++) {
			p_buffer[i] = AudioFrame(0.0f, 0.0f);
		}
		return p_frames;
	}
};

TEST_CASE("[AudioServer] Concurrent bus details swap and mix step") {
	int dummy_idx = AudioDriverManager::get_driver_count() - 1;
	AudioDriverDummy *dummy = AudioDriverDummy::get_dummy_singleton();
	REQUIRE(dummy != nullptr);

	dummy->set_use_threads(false);
	AudioDriverManager::initialize(dummy_idx);

	AudioServer *audio_server = memnew(AudioServer);
	audio_server->init();

	constexpr int PLAYBACK_COUNT = 16;
	Vector<Ref<TestSilentPlayback>> playbacks;
	Vector<AudioFrame> initial_vols;
	initial_vols.resize(AuSC::MAX_CHANNELS_PER_BUS);
	for (int c = 0; c < AuSC::MAX_CHANNELS_PER_BUS; c++) {
		initial_vols.write[c] = AudioFrame(0.5f, 0.5f);
	}
	StringName master_bus = SNAME("Master");

	for (int i = 0; i < PLAYBACK_COUNT; i++) {
		Ref<TestSilentPlayback> pb;
		pb.instantiate();
		playbacks.push_back(pb);
		audio_server->start_playback_stream(pb, master_bus, initial_vols);
	}

	std::atomic<bool> stop{ false };
	std::atomic<uint64_t> mixes{ 0 };

	struct MixThreadData {
		AudioDriverDummy *dummy;
		std::atomic<bool> *stop;
		std::atomic<uint64_t> *mixes;
	} mix_data{ dummy, &stop, &mixes };

	Thread mix_thread;
	mix_thread.start(
			[](void *p_userdata) {
				MixThreadData *d = static_cast<MixThreadData *>(p_userdata);
				Vector<int32_t> buf;
				buf.resize(512 * d->dummy->get_channels());
				while (!d->stop->load(std::memory_order_relaxed)) {
					d->dummy->mix_audio(512, buf.ptrw());
					d->mixes->fetch_add(1, std::memory_order_relaxed);
				}
			},
			&mix_data);

	HashMap<StringName, Vector<AudioFrame>> bus_volumes;
	Vector<AudioFrame> vols;
	vols.resize(AuSC::MAX_CHANNELS_PER_BUS);

	constexpr int FRAMES = 4000;
	uint64_t mem_before = 0;
	for (int f = 0; f < FRAMES; f++) {
		if (f == 100) {
			mem_before = Memory::get_mem_usage();
		}
		float v = 0.25f + 0.5f * float(f % 10) / 10.0f;
		for (int c = 0; c < AuSC::MAX_CHANNELS_PER_BUS; c++) {
			vols.write[c] = AudioFrame(v, v);
		}
		bus_volumes[master_bus] = vols;
		for (int i = 0; i < PLAYBACK_COUNT; i++) {
			audio_server->set_playback_bus_volumes_linear(playbacks[i], bus_volumes);
		}
		audio_server->update();
	}
	// 3900 frames * 16 playbacks = 62,400 retired bus details (~16 MB if leaked).
	// Verify retired blocks are actively reclaimed while playbacks keep playing.
	uint64_t mem_after = Memory::get_mem_usage();
	CHECK(mem_after < mem_before + 1024 * 1024);

	stop.store(true, std::memory_order_relaxed);
	mix_thread.wait_to_finish();

	CHECK(mixes.load() > 0);

	for (int i = 0; i < PLAYBACK_COUNT; i++) {
		audio_server->stop_playback_stream(playbacks[i]);
	}
	Vector<int32_t> drain_buf;
	drain_buf.resize(512 * dummy->get_channels());
	dummy->mix_audio(512, drain_buf.ptrw());
	audio_server->update();
	audio_server->update();

	audio_server->finish();
	memdelete(audio_server);
	dummy->set_use_threads(true);
}

} // namespace TestAudioServer
