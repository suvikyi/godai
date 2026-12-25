/**************************************************************************/
/*  test_safe_list.cpp                                                    */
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

TEST_FORCE_LINK(test_safe_list)

#include "core/os/thread.h"
#include "core/templates/safe_list.h"

#include <atomic>

namespace TestSafeList {

TEST_CASE("[SafeList] Basic insert, erase, and deferred cleanup") {
	SafeList<int *> list;
	int deleted_count = 0;

	int *a = new int(10);
	int *b = new int(20);
	list.insert(a);
	list.insert(b);

	{
		SafeList<int *>::Iterator it = list.begin();
		CHECK(it != list.end());

		list.erase(b, [&deleted_count](int *p) {
			delete p;
			deleted_count++;
		});
		// Cannot clean up while an iterator is still alive.
		CHECK_FALSE(list.maybe_cleanup());
		CHECK(deleted_count == 0);
		// Reading through the existing iterator must still be valid.
		CHECK(**it == 20);
	}

	// Once the iterator is destroyed, cleanup frees the erased node.
	CHECK(list.maybe_cleanup());
	CHECK(deleted_count == 1);

	list.erase(a, [&deleted_count](int *p) {
		delete p;
		deleted_count++;
	});
	CHECK(list.maybe_cleanup());
	CHECK(deleted_count == 2);
}

TEST_CASE("[SafeList] Concurrent begin and maybe_cleanup") {
	SafeList<int *> list;
	std::atomic<bool> stop{ false };
	std::atomic<uint64_t> reads{ 0 };

	struct ReaderData {
		SafeList<int *> *list;
		std::atomic<bool> *stop;
		std::atomic<uint64_t> *reads;
	} reader_data{ &list, &stop, &reads };

	Thread reader;
	reader.start(
			[](void *p_userdata) {
				ReaderData *d = static_cast<ReaderData *>(p_userdata);
				while (!d->stop->load(std::memory_order_relaxed)) {
					for (int *ptr : *d->list) {
						CHECK(*ptr == 0x5A5A5A5A);
						d->reads->fetch_add(1, std::memory_order_relaxed);
					}
				}
			},
			&reader_data);

	std::atomic<int> deleted{ 0 };
	constexpr int ITERATIONS = 50000;
	for (int i = 0; i < ITERATIONS; i++) {
		int *val = new int(0x5A5A5A5A);
		list.insert(val);
		list.erase(val, [&deleted](int *p) {
			*p = 0;
			delete p;
			deleted.fetch_add(1, std::memory_order_relaxed);
		});
		list.maybe_cleanup();
	}

	stop.store(true, std::memory_order_relaxed);
	reader.wait_to_finish();

	CHECK(list.maybe_cleanup());
	CHECK(deleted.load() == ITERATIONS);
	CHECK(reads.load() > 0);
}

} // namespace TestSafeList
