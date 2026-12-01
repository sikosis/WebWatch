/*
 * Copyright (c) 1999-2003 Matthijs Hollemans
 * 
 * Permission is hereby granted, free of charge, to any person obtaining a 
 * copy of this software and associated documentation files (the "Software"), 
 * to deal in the Software without restriction, including without limitation 
 * the rights to use, copy, modify, merge, publish, distribute, sublicense, 
 * and/or sell copies of the Software, and to permit persons to whom the 
 * Software is furnished to do so, subject to the following conditions:
 * 
 * The above copyright notice and this permission notice shall be included in 
 * all copies or substantial portions of the Software.
 * 
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR 
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, 
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE 
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER 
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING 
 * FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER 
 * DEALINGS IN THE SOFTWARE.
 */

#include <Alert.h>
#include <Deskbar.h>
#include <Directory.h>
#include <Entry.h>
#include <FindDirectory.h>
#include <InterfaceDefs.h>
#include <MenuItem.h>
#include <Path.h>
#include <PopUpMenu.h>
#include <Roster.h>
#include <String.h>
#include <errno.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

#include "WatchApp.h"
#include "WatchView.h"

#undef B_TRANSLATION_CONTEXT
#define B_TRANSLATION_CONTEXT "WatchView"

extern char** environ;

namespace {

constexpr uint32 kToggleStartup = 'wwst';

status_t StartupPath(BPath& path) {
	status_t status = find_directory(B_USER_SETTINGS_DIRECTORY, &path);
	if (status == B_OK)
		status = path.Append("boot/launch/WebWatch");
	return status;
}
//---------------------------------------------------------------------------------------------------------------------------------//


status_t CopyToStartup(const BPath& destination) {
	entry_ref ref;
	status_t status = be_roster->FindApp(APP_SIGNATURE, &ref);
	if (status != B_OK)
		return status;

	BPath source(&ref);
	if (source.InitCheck() != B_OK)
		return source.InitCheck();

	BPath directory;
	status = destination.GetParent(&directory);
	if (status != B_OK)
		return status;
	if (!BEntry(directory.Path()).IsDirectory()) {
		status = create_directory(directory.Path(), 0755);
		if (status != B_OK)
			return status;
	}

	// Stage outside launch so Haiku never starts a partially copied binary.
	BPath stagingDirectory;
	status = directory.GetParent(&stagingDirectory);
	if (status != B_OK)
		return status;
	BString templatePath(stagingDirectory.Path());
	templatePath << "/.webwatch-XXXXXX";
	std::vector<char> temporary(templatePath.String(),
		templatePath.String() + templatePath.Length() + 1);
	int fd = mkstemp(temporary.data());
	if (fd < 0)
		return errno;
	close(fd);

	char command[] = "cp";
	char preserve[] = "-p";
	char* args[] = {command, preserve, const_cast<char*>(source.Path()),
		temporary.data(), nullptr};
	pid_t child;
	status = posix_spawn(&child, "/boot/system/bin/cp", nullptr, nullptr,
		args, environ);
	if (status == B_OK) {
		int result;
		pid_t waited;
		do {
			waited = waitpid(child, &result, 0);
		} while (waited < 0 && errno == EINTR);
		if (waited < 0)
			status = errno;
		else if (!WIFEXITED(result) || WEXITSTATUS(result) != 0)
			status = B_ERROR;
		else if (rename(temporary.data(), destination.Path()) != 0)
			status = errno;
	}
	if (status != B_OK)
		unlink(temporary.data());
	return status;
}
//---------------------------------------------------------------------------------------------------------------------------------//


}


WatchView::WatchView()
	:
	BView(BRect(0, 0, 1, 1), 0, 0, 0)
{
}


WatchView::WatchView(BMessage* message)
	: BView(
		BRect(0, 0, 15, 15), DESKBAR_ITEM_NAME, B_FOLLOW_NONE,
		B_WILL_DRAW | B_PULSE_NEEDED) 
{
	oldTime = 0;

	//SetFont(be_bold_font);
	SetFont(be_plain_font);
	
	// Calculate the maximum width for our replicant. Note that the Deskbar
	// accepts replicants that are wider than 16 pixels, but not replicants
	// that are higher than 16 pixels.

	float width = StringWidth("@999") + 4;
	ResizeTo(width, 15);

	SetViewColor(B_TRANSPARENT_COLOR);
}


WatchView* WatchView::Instantiate(BMessage* archive)
{
	if (validate_instantiation(archive, REPLICANT_CLASS)) 
	{
		return new WatchView(archive);
	}

	return NULL;
}


status_t WatchView::Archive(BMessage* archive, bool deep) const
{
	super::Archive(archive, deep);
  
	archive->AddString("add_on", APP_SIGNATURE);
	archive->AddString("class", REPLICANT_CLASS);

	return B_OK;
}


void WatchView::Draw(BRect updateRect)
{
	super::Draw(updateRect);

	char string[5];
	sprintf(string, "@%03" B_PRId32, GetInternetTime());
	
	font_height height;         // center the text horizontally
	GetFontHeight(&height);     // and vertically in the Deskbar
	BRect rect = Bounds();
	float width = StringWidth(string);
	float x = 1 + (rect.Width() - width)/2;
	float y = height.ascent
			    + (rect.Height() - (height.ascent + height.descent))/2;

	SetHighColor(Parent()->ViewColor());
	FillRect(updateRect);

	SetLowColor(Parent()->ViewColor());
	SetHighColor(ui_color(B_MENU_ITEM_TEXT_COLOR));
	SetDrawingMode(B_OP_OVER);
	DrawString(string, BPoint(x, y));
}


void WatchView::MouseDown(BPoint point) 
{
	BPopUpMenu* menu = new BPopUpMenu("WatchView", false, false);

	menu->AddItem(new BMenuItem(
		B_TRANSLATE("About"), 
		new BMessage(B_ABOUT_REQUESTED)));

	BPath path;
	BMenuItem* startup = new BMenuItem(B_TRANSLATE("Open at startup"),
		new BMessage(kToggleStartup));
	startup->SetEnabled(StartupPath(path) == B_OK);
	if (startup->IsEnabled())
		startup->SetMarked(BEntry(path.Path()).Exists());
	menu->AddItem(startup);

	menu->AddItem(new BMenuItem(
		B_TRANSLATE("Quit"), new BMessage(B_QUIT_REQUESTED)));

	menu->SetTargetForItems(this);

	ConvertToScreen(&point); 
	menu->Go(point, true, false, true); 

	delete menu;
}


void WatchView::MessageReceived(BMessage* msg)
{
	switch (msg->what) 
	{
		case B_ABOUT_REQUESTED: OnAboutRequested();          break;
		case kToggleStartup:    OnStartupToggled();          break;
		case B_QUIT_REQUESTED:  OnQuitRequested();           break;
		default:                super::MessageReceived(msg); break;
	}
}


void WatchView::OnStartupToggled() {
	BPath path;
	status_t status = StartupPath(path);
	if (status == B_OK) {
		BEntry entry(path.Path());
		if (entry.Exists()) {
			if (unlink(path.Path()) != 0)
				status = errno;
		} else
			status = CopyToStartup(path);
	}

	if (status != B_OK) {
		BAlert* alert = new BAlert(nullptr,
			B_TRANSLATE("Could not change the WebWatch startup setting."),
			B_TRANSLATE("OK"));
		alert->Go(nullptr);
	}
}
//---------------------------------------------------------------------------------------------------------------------------------//


void WatchView::OnAboutRequested() {
	BString text = B_TRANSLATE("WebWatch %1"
		"\nAn internet time clock for your Deskbar\n\n"
		"Created by Matthijs Hollemans\n"
		"mahlzeit@users.sourceforge.net\n\n"
		"Thanks to Jason Parks for his help.\n");
	text.ReplaceFirst("%1", VERSION);
	text << "\nNovember 2026 - Revived by Sikosis";
	BAlert* alert = new BAlert(NULL, text.String(), B_TRANSLATE("OK"));
	alert->SetFlags(alert->Flags() | B_CLOSE_ON_ESCAPE);
	alert->Go(NULL);
}
//---------------------------------------------------------------------------------------------------------------------------------//


void WatchView::OnQuitRequested()
{
	// According to the Be Book, we are not allowed to do this
	// since we're a view that's sitting on the Deskbar's shelf.
	// But it works just fine for me, and I see no other way to
	// make a Deskbar replicant quit itself.

	BDeskbar deskbar;
	deskbar.RemoveItem(DESKBAR_ITEM_NAME);
}


void WatchView::Pulse()
{
	int32 currentTime = GetInternetTime();
	if (oldTime != currentTime)
	{
		oldTime = currentTime;
		Invalidate();
	}
}


int32 WatchView::GetInternetTime()
{
	// First we get the current time as the number of seconds since
	// 1 January 1970 GMT and add an hour's worth of seconds to adjust
	// for the Biel Mean Time (BMT). Then we get the number of seconds
	// that have passed today, and divide it with the length of a beat
	// to get the number of elapsed beats.

	return (int32) (((real_time_clock() + 3600) % 86400) / 86.4);
}

