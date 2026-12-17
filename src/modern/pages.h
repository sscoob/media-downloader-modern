/*
 *  Media Downloader Modern: presentation layer on top of Media Downloader.
 *  Licensed under GPLv2+, same as the rest of the project.
 */

#ifndef MODERN_PAGES_H
#define MODERN_PAGES_H

#include "theme.h"

namespace modern
{
	// Per-page builders. They only move existing widgets into layouts.
	void buildDownloadPage( Ui::MainWindow&,const std::function< void() >& openFolder ) ;
	void buildBatchPage( Ui::MainWindow&,const std::function< int() >& retryFailed,const std::function< int() >& clearDone ) ;
	void buildPlaylistPage( Ui::MainWindow&,const std::function< int() >& retryFailed,const std::function< int() >& clearDone ) ;
	void buildLibraryPage( Ui::MainWindow& ) ;
	void buildSettingsPage( Ui::MainWindow& ) ;
	void buildAboutPage( Ui::MainWindow& ) ;

	// v7.0.0 page builder overloads taking the full ShellActions contract.
	void buildDownloadPage( Ui::MainWindow&,const ShellActions& actions ) ;
	void buildBatchPage( Ui::MainWindow&,const ShellActions& actions ) ;
	void buildPlaylistPage( Ui::MainWindow&,const ShellActions& actions ) ;
	void buildLibraryPage( Ui::MainWindow&,const ShellActions& actions ) ;
	void buildSettingsPage( Ui::MainWindow&,const ShellActions& actions ) ;
	void buildAboutPage( Ui::MainWindow&,const ShellActions& actions ) ;

	// Sidebar, page header and window chrome. Calls all builders above.
	void buildShell( QWidget * window,Ui::MainWindow&,const ShellActions& actions ) ;

	// Call after Ui::MainWindow::retranslateUi.
	void retranslateShell() ;
}

#endif
