/*
 *
 *  Copyright (c) 2021
 *  name : Francis Banyikwa
 *  email: mhogomchungu@gmail.com
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include "mainwindow.h"
#include "utility.h"
#include "tabmanager.h"
#include "modern/theme.h"
#include "modern/translate.h"
#include "modern/motion.h"

#include "context.hpp"
#include "settings.h"
#include "themes.h"
#include "translator.h"

#include <QGuiApplication>
#include <QMessageBox>
#include <QStyleHints>

#include <csignal>

MainWindow::MainWindow( QApplication& app,
			settings& s,
			translator& t,
			const engines::enginePaths& paths,
			const utility::cliArguments& args ) :
	m_trayIcon( s.getIcon( "media-downloader" ) ),
	m_qApp( app ),
	m_appName( "Media Downloader" ),
	m_ui( this ),
	m_logger( m_ui.plainTextEditLogger(),this,s ),
	m_engines( m_logger,paths,s,utility::loggerID() ),
	m_printOutPut( args ),
	m_tabManager( s,t,m_engines,m_logger,m_ui.get(),*this,*this,m_appName,m_printOutPut ),
	m_settings( s ),
	m_showTrayIcon( s.showTrayIcon() ),
	m_shortcut( this )
{
	m_logger.setContext( m_tabManager.ctx() ) ;

	modern::setMotion( s.smoothAnimations(),[ &s ]( bool e ){ s.setSmoothAnimations( e ) ; } ) ;

	// The old layout stays in mainwindow.ui, this moves its widgets into the new one
	modern::ShellActions shellActions ;
	shellActions.openFolder = [ &s ](){ utility::openDownloadFolderPath( s.downloadFolder() ) ; } ;
	shellActions.retryBatchFailed = [ this ](){ return m_tabManager.batchDownloader().retryFailed() ; } ;
	shellActions.clearBatchDone = [ this ](){ return m_tabManager.batchDownloader().clearFinished() ; } ;
	shellActions.retryPlaylistFailed = [ this ](){ return m_tabManager.playlistDownloader().retryFailed() ; } ;
	shellActions.clearPlaylistDone = [ this ](){ return m_tabManager.playlistDownloader().clearFinished() ; } ;
	shellActions.setTrayTooltip = [ this ]( const QString& tip ){ m_trayIcon.setToolTip( tip ) ; } ;

	modern::buildShell( this,m_ui.get(),shellActions ) ;

#if QT_VERSION >= QT_VERSION_CHECK( 6,5,0 )
	connect( QGuiApplication::styleHints(),&QStyleHints::colorSchemeChanged,this,[ this ]( Qt::ColorScheme ){

		if( m_settings.themeName() == "Platform Default" ){

			themes( "Platform Default",m_engines.engineDirPaths().themePath() ).set( m_qApp ) ;
			modern::refreshTheme( this ) ;
		}
	} ) ;
#endif

	MainWindow::setUpSignals( this ) ;

	auto signalTimer = new QTimer( this ) ;

	connect( signalTimer,&QTimer::timeout,[ this ](){

		if( MainWindow::consumeSignal() ){

			this->quitApp() ;
		}
	} ) ;

	signalTimer->start( 250 ) ;

	this->setTitle( m_appName ) ;

	qRegisterMetaType< utility::networkReply >() ;
	qRegisterMetaType< reportFinished >() ;

	m_settings.setMainWindowDimensions( this->window() ) ;

	this->window()->setWindowIcon( m_trayIcon.icon() ) ;

	auto debugAction = new QAction( this ) ;

	debugAction->setShortcut( QKeySequence( Qt::CTRL | Qt::SHIFT | Qt::Key_D ) ) ;

	connect( debugAction,&QAction::triggered,[](){

		utility::cliArguments::setDebug( true ) ;
	} ) ;

	this->addAction( debugAction ) ;

	auto m = new QMenu( this ) ;

	auto showHideAc = m->addAction( tr( "Show" ) ) ;

	connect( m,&QMenu::aboutToShow,this,[ this,showHideAc ](){

		showHideAc->setText( ( this->isVisible() && !this->isMinimized() ) ? tr( "Hide" ) : tr( "Show" ) ) ;
	} ) ;

	connect( showHideAc,&QAction::triggered,this,[ this ](){

		if( this->isVisible() && !this->isMinimized() ){

			this->hide() ;
		}else{
			this->setWindowState( this->windowState() & ~Qt::WindowMinimized ) ;
			this->show() ;
			this->raise() ;
			this->activateWindow() ;
		}
	} ) ;

	auto openDirAc = t.addAction( m,{ tr( "Open Download Folder" ),"Open Download Folder","Open Download Folder" },true ) ;

	connect( openDirAc,&QAction::triggered,this,[ &s ](){

		utility::openDownloadFolderPath( s.downloadFolder() ) ;
	} ) ;

	m->addSeparator() ;

	auto ac = t.addAction( m,{ tr( "Quit" ),"Quit","Quit" },true ) ;

	connect( ac,&QAction::triggered,[ this ](){

		this->quitApp() ;
	} ) ;

	m_trayIcon.setContextMenu( m ) ;
	m_trayIcon.setToolTip( m_appName ) ;

	auto qe = Qt::QueuedConnection ;

	connect( this,&MainWindow::processEventSignal,this,&MainWindow::processEventSlot,qe ) ;

	connect( &m_trayIcon,&QSystemTrayIcon::activated,[ this ]( QSystemTrayIcon::ActivationReason e ){

		if( e != QSystemTrayIcon::Trigger ){

			// The context menu must not toggle the window and
			// a double click has already been reported as a single one
			return ;
		}

		if( this->isVisible() && !this->isMinimized() ){

			if( m_showTrayIcon ){

				this->hide() ;
			}
		}else{
			this->setWindowState( this->windowState() & ~Qt::WindowMinimized ) ;
			this->show() ;
			this->raise() ;
			this->activateWindow() ;
		}
	} ) ;

	m_hideTrayIcon.setSingleShot( true ) ;

	connect( &m_hideTrayIcon,&QTimer::timeout,this,[ this ](){

		m_trayIcon.setVisible( m_showTrayIcon ) ;
	} ) ;

	if( m_showTrayIcon ){

		if( QSystemTrayIcon::isSystemTrayAvailable() ){

			m_trayIcon.show() ;
		}else{
			auto trayTimer = new QTimer( this ) ;
			auto counter = std::make_shared< int >( 0 ) ;
			connect( trayTimer,&QTimer::timeout,this,[ this,trayTimer,counter ](){

				if( QSystemTrayIcon::isSystemTrayAvailable() || ++( *counter ) >= 5 ){

					m_trayIcon.show() ;
					trayTimer->stop() ;
					trayTimer->deleteLater() ;
				}
			} ) ;
			trayTimer->start( 1000 ) ;
		}
	}

	paths.confirmPaths( m_logger ) ;
}

void MainWindow::showTrayIcon( bool e )
{
	m_showTrayIcon = e ;

	if( e ){

		m_trayIcon.show() ;
	}else{
		m_trayIcon.hide() ;
	}
}

void MainWindow::keyPressEvent( QKeyEvent * e )
{
	auto key = static_cast< Qt::Key >( e->key() ) ;

	if( e->modifiers() & Qt::CTRL ){

		if( key == Qt::Key_D ){

			m_tabManager.keyPressed( utility::mainWindowKeyCombo::CTRL_D ) ;

		}else if( key == Qt::Key_A ){

			m_tabManager.keyPressed( utility::mainWindowKeyCombo::CTRL_A ) ;
		}
	}else{
		if( key == Qt::Key_Enter || key == Qt::Key_Return ){

			m_tabManager.keyPressed( utility::mainWindowKeyCombo::ENTER ) ;
		}
	}

	QWidget::keyPressEvent( e ) ;
}

void MainWindow::retranslateUi()
{
	m_ui.retranslateUi( this ) ;

	modern::retranslateShell() ;
	modern::retranslateTexts( this ) ;
}

void MainWindow::setTitle( const QString& m )
{
	if( m.isEmpty() ){

		this->resetTitle() ;
	}else{
		this->window()->setWindowTitle( m ) ;
	}
}

void MainWindow::resetTitle()
{
	this->setTitle( m_appName ) ;
}

void MainWindow::Show()
{
	this->show() ;
}

void MainWindow::processEvent( const QByteArray& m )
{
	emit this->processEventSignal( m ) ;
}

void MainWindow::processEventSlot( const QByteArray& e )
{
	m_tabManager.gotEvent( e ) ;

	auto json = utility::jsonDoc( e ) ;

	// Started again without a link: the user is looking for the window
	if( json.valid() && utility::event( json.toObject() ).url().isEmpty() ){

		this->setWindowState( this->windowState() & ~Qt::WindowMinimized ) ;
		this->show() ;
		this->raise() ;
		this->activateWindow() ;
	}
}

void MainWindow::quitApp()
{
	m_settings.setTabNumber( m_ui.currentIndex() ) ;

	m_tabManager.exiting() ;

	if( m_dataNotSaved ){

		m_dataNotSaved = false ;
		this->saveData() ;
	}

	QCoreApplication::quit() ;
}

void MainWindow::saveData()
{
	m_tabManager.batchDownloader().saveData() ;
	m_tabManager.playlistDownloader().saveData() ;
}

void MainWindow::notifyOnDownloadComplete( const QString& e )
{
	this->showNotification( "Download Complete",e ) ;
}

void MainWindow::notifyOnAllDownloadComplete( const QString& e )
{
	this->showNotification( "All Downloads Complete",e ) ;
}

void MainWindow::showNotification( const QString& title,const QString& e )
{
	auto m = QSystemTrayIcon::Information ;
	auto s = m_settings.desktopNotificationTimeOut() ;

	if( !m_trayIcon.isVisible() ){

		// A hidden tray icon ignores showMessage()
		m_trayIcon.show() ;
	}

	if( !m_showTrayIcon ){

		m_hideTrayIcon.start( s + 1000 ) ;
	}

	m_trayIcon.showMessage( title,e,m,s ) ;
}

MainWindow::~MainWindow()
{
	m_settings.saveMainWindowDimensions( this->window()->saveGeometry() ) ;
}

MainWindow * MainWindow::m_mainWindow ;

namespace
{
	volatile std::sig_atomic_t s_pendingTerminationSignal = 0 ;
}

bool MainWindow::consumeSignal()
{
	if( s_pendingTerminationSignal != 0 ){

		s_pendingTerminationSignal = 0 ;
		return true ;
	}

	return false ;
}

void MainWindow::setUpSignals( MainWindow * m )
{
	m_mainWindow = m ;
	s_pendingTerminationSignal = 0 ;
	MainWindow::setUpSignal( SIGTERM,SIGINT ) ;
}

void MainWindow::signalHandler( int )
{
	s_pendingTerminationSignal = 1 ;
}

void MainWindow::setUpSignal( int sig )
{
	std::signal( sig,MainWindow::signalHandler ) ;
}

void MainWindow::closeEvent( QCloseEvent * e )
{
	if( m_showTrayIcon ){

		// An accepted event closes the last window and that quits the application
		e->ignore() ;

		this->hide() ;
	}else{
		auto basicRunning = m_ui.get().pbCancel->isEnabled() && !m_ui.get().pbCancel->property( "modernListOnly" ).toBool() ;
		auto running = basicRunning || m_tabManager.batchDownloader().hasRunning() || m_tabManager.playlistDownloader().hasRunning() ;

		if( running && qEnvironmentVariable( "MDM_SNAPSHOTS" ).isEmpty() ){

			auto ans = QMessageBox::question(
				this,
				m_appName,
				tr( "Downloads are still running. Quit anyway?" ),
				QMessageBox::Yes | QMessageBox::No,
				QMessageBox::No ) ;

			if( ans != QMessageBox::Yes ){

				e->ignore() ;
				return ;
			}
		}

		this->quitApp() ;
	}
}
