/*
 *  Test builds only (cmake -DMODERN_SNAPSHOTS=ON). Never part of a release.
 *  MDM_SNAPSHOTS=<folder>: walks through the pages, saves a picture of each, then quits.
 */

#include "constants.h"
#include "extras.h"
#include "textparse.h"
#include "theme.h"
#include "widgets.h"

#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTabWidget>
#include <QTableWidget>
#include <QTimer>
#include <QWindow>

#include <qpa/qwindowsysteminterface.h>

#include <memory>
#include <vector>

namespace modern
{
void startSnapshots( QWidget * window )
{
	auto dir = qEnvironmentVariable( "MDM_SNAPSHOTS" ) ;

	if( dir.isEmpty() ){

		return ;
	}

	QDir().mkpath( dir ) ;
	QFile::remove( dir + "/checks.txt" ) ;

	auto find = [ window ]( const char * name ){

		auto w = window->findChild< QWidget * >( name ) ;

		if( !w ){

			qWarning( "snapshot: missing %s",name ) ;
		}

		return w ;
	} ;

	auto pages = static_cast< QTabWidget * >( find( "tabWidget" ) ) ;
	auto url   = static_cast< QLineEdit * >( find( "lineEditURL" ) ) ;

	auto shot = [ window,dir ]( const QString& name ){

		window->grab().save( dir + "/" + name + ".png" ) ;

		qInfo( "snapshot: %s",qPrintable( name ) ) ;
	} ;

	// Goes the same way as a real key: through the shortcut map first
	auto key = [ window ]( int k,Qt::KeyboardModifiers m = Qt::NoModifier ){

		auto w = window->windowHandle() ;

		QWindowSystemInterface::handleKeyEvent< QWindowSystemInterface::SynchronousDelivery >( w,QEvent::KeyPress,k,m ) ;
		QWindowSystemInterface::handleKeyEvent< QWindowSystemInterface::SynchronousDelivery >( w,QEvent::KeyRelease,k,m ) ;
	} ;

	auto check = [ dir ]( const char * what,bool ok ){

		QFile f( dir + "/checks.txt" ) ;

		if( f.open( QIODevice::Append | QIODevice::Text ) ){

			f.write( QByteArray( ok ? "PASS " : "FAIL " ) + what + QByteArray( 1,10 ) ) ;
		}
	} ;

	auto sheetOpen = [ pages ](){

		for( auto w : pages->parentWidget()->findChildren< QWidget * >( QString(),Qt::FindDirectChildrenOnly ) ){

			if( w->metaObject() == &QWidget::staticMetaObject && w->maximumWidth() == 0 ){

				return !w->isHidden() ;
			}
		}

		return false ;
	} ;

	using Step = std::function< void() > ;

	auto steps = std::make_shared< std::vector< Step > >() ;

	auto add = [ steps ]( Step s ){ steps->push_back( std::move( s ) ) ; } ;

	add( [ = ](){ shot( "01-download-empty" ) ; } ) ;
	add( [ = ](){ QApplication::clipboard()->setText( "https://www.youtube.com/watch?v=aqz-KE-bpKQ" ) ; } ) ;
	add( [ = ](){ shot( "02-download-clipboard-chip" ) ; } ) ;
	add( [ = ](){ url->setText( "https://example.com/video" ) ; } ) ;
	add( [ = ](){ shot( "03-download-filled" ) ; } ) ;
	add( [ = ](){

		auto log    = static_cast< QPlainTextEdit * >( find( "plainTextEditLogger" ) ) ;
		auto cancel = static_cast< QPushButton * >( find( "pbCancel" ) ) ;

		cancel->setEnabled( true ) ;
		log->appendPlainText( "[download]  42.0% of 10.00MiB at 1.00MiB/s ETA 00:06" ) ;
	} ) ;
	add( [ = ](){ shot( "04-download-running" ) ; } ) ;
	add( [ = ](){

		auto log    = static_cast< QPlainTextEdit * >( find( "plainTextEditLogger" ) ) ;
		auto cancel = static_cast< QPushButton * >( find( "pbCancel" ) ) ;

		log->appendPlainText( "ERROR: [generic] Unable to download webpage: HTTP Error 404: Not Found" ) ;
		log->appendPlainText( "[media-downloader] Download Failed(ErrorCode=1)" ) ;
		cancel->setEnabled( false ) ;
	} ) ;
	add( [ = ](){ shot( "05-download-failed" ) ; } ) ;
	add( [ = ](){ toast( "Error copied" ) ; } ) ;
	add( [ = ](){ shot( "06-toast" ) ; } ) ;
	add( [ = ](){ pages->setCurrentIndex( 1 ) ; } ) ;
	add( [ = ](){ shot( "07-batch" ) ; } ) ;
	add( [ = ](){

		auto edit = static_cast< QLineEdit * >( find( "lineEditBDUrl" ) ) ;
		auto add  = static_cast< QPushButton * >( find( "pbBDAdd" ) ) ;

		edit->setText( "https://example.com/first.mp4 https://example.com/second.mp4" ) ;
		add->click() ;
	} ) ;
	add( [ = ](){ shot( "07b-batch-rows" ) ; } ) ;
	add( [ = ](){ pages->setCurrentIndex( 2 ) ; } ) ;
	add( [ = ](){ shot( "08-playlist" ) ; } ) ;
	add( [ = ](){ pages->setCurrentIndex( 3 ) ; } ) ;
	add( [ = ](){ shot( "09-library" ) ; } ) ;
	add( [ = ](){ pages->setCurrentIndex( 4 ) ; } ) ;
	add( [ = ](){ shot( "10-settings" ) ; } ) ;
	add( [ = ](){ pages->setCurrentIndex( 5 ) ; } ) ;
	add( [ = ](){ shot( "11-about" ) ; } ) ;
	add( [ = ](){ pages->setCurrentIndex( 0 ) ; } ) ;
	add( [ = ](){ window->activateWindow() ; key( Qt::Key_F1 ) ; } ) ;
	add( [ = ](){ check( "F1 opens the shortcut list",sheetOpen() ) ; shot( "12-shortcuts" ) ; } ) ;
	add( [ = ](){ key( Qt::Key_Escape ) ; } ) ;
	add( [ = ](){ check( "Esc closes it",!sheetOpen() ) ; } ) ;
	add( [ = ](){ key( Qt::Key_Comma,Qt::ControlModifier ) ; } ) ;
	add( [ = ](){ check( "Ctrl+, opens Settings",pages->currentIndex() == 4 ) ; key( Qt::Key_Left,Qt::AltModifier ) ; } ) ;
	add( [ = ](){ check( "Alt+Left goes back",pages->currentIndex() == 0 ) ; key( Qt::Key_Right,Qt::AltModifier ) ; } ) ;
	add( [ = ](){ check( "Alt+Right goes forward",pages->currentIndex() == 4 ) ; pages->setCurrentIndex( 0 ) ; } ) ;
	add( [ = ](){
		// Verify Ctrl+F does not steal focus while on Download page
		window->setFocus() ;
		key( Qt::Key_F,Qt::ControlModifier ) ;
		auto f = qobject_cast< QLineEdit * >( QApplication::focusWidget() ) ;
		check( "Ctrl+F ignored outside Library",!( f && f->parentWidget() == find( "tabLibrary" ) ) ) ;

		// Verify expanded playlist link detection, timestamp parsing, and byte size formatting
		url->setText( "<https://www.youtube.com/playlist?list=PL123456>" ) ;
		check( "Wrapped URL is unwrapped automatically",url->text() == "https://www.youtube.com/playlist?list=PL123456" ) ;
		check( "Playlist URL is detected",isPlaylistLink( url->text() ) ) ;
		check( "Watch URL with list param is playlist",isPlaylistLink( QStringLiteral( "https://www.youtube.com/watch?v=aqz-KE-bpKQ&list=PL123456" ) ) ) ;
		check( "SoundCloud sets URL is playlist",isPlaylistLink( QStringLiteral( "https://soundcloud.com/artist/sets/album" ) ) ) ;
		check( "Single video URL is not playlist",!isPlaylistLink( "https://www.youtube.com/watch?v=aqz-KE-bpKQ" ) ) ;
		check( "normalizeTimeStamp 90 -> 00:01:30",normalizeTimeStamp( QStringLiteral( "90" ) ) == QStringLiteral( "00:01:30" ) ) ;
		check( "normalizeTimeStamp 1:05 -> 00:01:05",normalizeTimeStamp( QStringLiteral( "1:05" ) ) == QStringLiteral( "00:01:05" ) ) ;
		check( "parseTimeStampSeconds 00:01:30 -> 90",parseTimeStampSeconds( QStringLiteral( "00:01:30" ) ) == 90 ) ;
		check( "formatByteSize 1 MiB is non-empty",!formatByteSize( 1024 * 1024 ).isEmpty() ) ;
		url->clear() ;

		// Verify progressIn skips title percent
		check( "progressIn ignores percent in title",progressIn( "100% Real Video\nDownloading..." ) < 0 ) ;
		check( "progressIn reads real progress line",qFuzzyCompare( progressIn( "100% Real Video\n42.5% of 10MiB" ),42.5 ) ) ;

		key( Qt::Key_3,Qt::ControlModifier ) ;
	} ) ;
	add( [ = ](){ check( "Ctrl+3 opens Playlist",pages->currentIndex() == 2 ) ; window->setFocus() ; key( Qt::Key_L,Qt::ControlModifier ) ; } ) ;
	add( [ = ](){ check( "Ctrl+L focuses the playlist link box",QApplication::focusWidget() == find( "lineEditPLUrl" ) ) ; } ) ;
	add( [ = ](){

		// Ctrl+V inside a text box is the normal paste
		auto e = static_cast< QLineEdit * >( find( "lineEditPLUrl" ) ) ;

		e->clear() ;
		QApplication::clipboard()->setText( "https://example.com/third.mp4" ) ;
		key( Qt::Key_V,Qt::ControlModifier ) ;
		check( "Ctrl+V in a text box pastes there",e->text() == "https://example.com/third.mp4" ) ;
		e->clear() ;
	} ) ;
	auto beforeBatch = std::make_shared< int >( 0 ) ;

	add( [ = ](){ pages->setCurrentIndex( 1 ) ; } ) ;
	add( [ = ](){

		auto table = static_cast< QTableWidget * >( find( "tableWidgetBD" ) ) ;

		table->setFocus() ;
		*beforeBatch = table->rowCount() ;
		key( Qt::Key_V,Qt::ControlModifier ) ;
	} ) ;
	add( [ = ](){

		auto table = static_cast< QTableWidget * >( find( "tableWidgetBD" ) ) ;

		check( "Ctrl+V outside a text box adds the link to Batch",table->rowCount() == *beforeBatch + 1 ) ;

		*beforeBatch = table->rowCount() ;
		table->setFocus() ;
		QApplication::clipboard()->setText( "https://example.com/multi1.mp4\nhttps://example.com/multi2.mp4" ) ;
		key( Qt::Key_V,Qt::ControlModifier ) ;
	} ) ;
	add( [ = ](){

		auto table = static_cast< QTableWidget * >( find( "tableWidgetBD" ) ) ;

		check( "Multi-link Ctrl+V adds all links to Batch",table->rowCount() == *beforeBatch + 2 ) ;
	} ) ;
	add( [ = ](){ shot( "12b-after-paste" ) ; } ) ;
	add( [ = ](){ window->setFocus() ; key( Qt::Key_F,Qt::ControlModifier ) ; } ) ;
	add( [ = ](){

		auto e = qobject_cast< QLineEdit * >( QApplication::focusWidget() ) ;
		auto table = static_cast< QTableWidget * >( find( "tableWidgetBD" ) ) ;

		check( "Ctrl+F focuses Batch search",e && e->property( "modernSearch" ).toBool() ) ;

		if( e && table ){

			e->setText( "multi1" ) ;

			int hiddenFlagged = 0 ;

			for( int i = 0 ; i < table->rowCount() ; i++ ){

				auto it1 = table->item( i,1 ) ;

				if( table->isRowHidden( i ) && it1 && it1->data( FilterHiddenRole ).toBool() ){

					hiddenFlagged++ ;
				}
			}

			check( "Batch search sets FilterHiddenRole on hidden col 1 rows",hiddenFlagged >= 2 ) ;
			e->clear() ;
			check( "Clearing Batch search restores all rows",!table->isRowHidden( 0 ) ) ;
		}

		pages->setCurrentIndex( pageIndex( PageIndex::Settings ) ) ;
	} ) ;
	add( [ = ](){ window->setFocus() ; key( Qt::Key_F,Qt::ControlModifier ) ; } ) ;
	add( [ = ](){

		auto e = qobject_cast< QLineEdit * >( QApplication::focusWidget() ) ;

		check( "Ctrl+F focuses Settings search",e && e->property( "modernSearch" ).toBool() ) ;
		pages->setCurrentIndex( pageIndex( PageIndex::Library ) ) ;
	} ) ;
	add( [ = ](){
		auto table = static_cast< QTableWidget * >( find( "tableWidgetLibrary" ) ) ;

		if( table ){

			table->setRowCount( 0 ) ;
			table->insertRow( 0 ) ;
			table->setItem( 0,0,new QTableWidgetItem( QString() ) ) ;
			table->setItem( 0,1,new QTableWidgetItem( QStringLiteral( "demo-video.mp4" ) ) ) ;
			table->insertRow( 1 ) ;
			table->setItem( 1,0,new QTableWidgetItem( QString() ) ) ;
			table->setItem( 1,1,new QTableWidgetItem( QStringLiteral( "demo-song.mp3" ) ) ) ;
		}

		window->setFocus() ;
		key( Qt::Key_F,Qt::ControlModifier ) ;
	} ) ;
	add( [ = ](){

		auto e = qobject_cast< QLineEdit * >( QApplication::focusWidget() ) ;

		check( "Ctrl+F focuses the library search",e && e->parentWidget() == find( "tabLibrary" ) ) ;

		if( e ){

			e->setText( "song" ) ;
		}
	} ) ;
	add( [ = ](){

		auto table = static_cast< QTableWidget * >( find( "tableWidgetLibrary" ) ) ;

		int shown = 0 ;

		for( int i = 0 ; i < table->rowCount() ; i++ ){

			shown += table->isRowHidden( i ) ? 0 : 1 ;
		}

		check( "Library search hides other rows",shown == 1 && table->rowCount() == 2 ) ;
		shot( "12c-library-search" ) ;

		auto f = QApplication::focusWidget() ;

		check( qPrintable( "focus before Esc: " + QString( f ? f->metaObject()->className() : "none" ) + " " + ( f ? f->objectName() : QString() ) ),true ) ;

		key( Qt::Key_Escape ) ;
	} ) ;
	add( [ = ](){

		auto table = static_cast< QTableWidget * >( find( "tableWidgetLibrary" ) ) ;

		check( "Esc in the search shows every row again",!table->isRowHidden( 0 ) && !table->isRowHidden( 1 ) ) ;
		pages->setCurrentIndex( 0 ) ;
	} ) ;
	add( [ = ](){ window->resize( 1200,760 ) ; } ) ;
	add( [ = ](){ shot( "13-wide" ) ; } ) ;
	add( [ = ](){ window->resize( 780,600 ) ; } ) ;
	add( [ = ](){
		check( "Window minimum size fits 780x600",window->minimumWidth() <= 780 && window->minimumHeight() <= 600 ) ;
		shot( "14-compact-download" ) ;
	} ) ;
	add( [ = ](){ pages->setCurrentIndex( 1 ) ; } ) ;
	add( [ = ](){ shot( "15-compact-batch" ) ; } ) ;
	add( [ = ](){ pages->setCurrentIndex( pageIndex( PageIndex::Playlist ) ) ; } ) ;
	add( [ = ](){ shot( "15b-compact-playlist" ) ; } ) ;
	add( [ = ](){ pages->setCurrentIndex( 3 ) ; } ) ;
	add( [ = ](){ shot( "16-compact-library" ) ; } ) ;
	add( [ = ](){ pages->setCurrentIndex( pageIndex( PageIndex::Settings ) ) ; } ) ;
	add( [ = ](){ shot( "16b-compact-settings" ) ; } ) ;
	add( [ = ](){ pages->setCurrentIndex( pageIndex( PageIndex::About ) ) ; } ) ;
	add( [ = ](){ shot( "16c-compact-about" ) ; } ) ;

	// Command Palette (Ctrl+K)
	add( [ = ](){
		pages->setCurrentIndex( pageIndex( PageIndex::Download ) ) ;
		window->resize( 1200,760 ) ;
	} ) ;
	add( [ = ](){ openCommandPalette( window ) ; } ) ;
	add( [ = ](){
		check( "Command Palette opens overlay",hasActiveOverlay( window ) ) ;
		shot( "17-command-palette" ) ;
	} ) ;
	add( [ = ](){ key( Qt::Key_Escape ) ; } ) ;
	add( [ = ](){ check( "Esc closes Command Palette",!hasActiveOverlay( window ) ) ; } ) ;

	// Recent Downloads Drawer (Ctrl+H)
	add( [ = ](){
		recordDownload( QStringLiteral( "Sample Video" ),
				QStringLiteral( "https://example.com/sample.mp4" ),
				QString(),
				QStringLiteral( "yt-dlp" ),
				1048576 ) ;
		key( Qt::Key_H,Qt::ControlModifier ) ;
	} ) ;
	add( [ = ](){
		check( "Recent Downloads drawer opens overlay",hasActiveOverlay( window ) ) ;
		shot( "18-recent-history" ) ;
	} ) ;
	add( [ = ](){ key( Qt::Key_Escape ) ; } ) ;
	add( [ = ](){ check( "Esc closes Recent Downloads drawer",!hasActiveOverlay( window ) ) ; } ) ;

	// Live Theme Switch
	auto initialThemeIndex = std::make_shared< int >( -1 ) ;
	auto switchedToLight   = std::make_shared< bool >( false ) ;

	add( [ = ](){
		auto combo = window->findChild< QComboBox * >( "comboBoxConfigureDarkTheme" ) ;

		if( combo ){

			*initialThemeIndex = combo->currentIndex() ;

			for( int i = 0 ; i < combo->count() ; i++ ){

				if( combo->itemData( i ).toString().compare( QStringLiteral( "Light" ),Qt::CaseInsensitive ) == 0 ||
				    combo->itemText( i ).compare( QStringLiteral( "Light" ),Qt::CaseInsensitive ) == 0 ){

					combo->setCurrentIndex( i ) ;
					*switchedToLight = true ;
					break ;
				}
			}
		}
	} ) ;
	add( [ = ](){
		check( "Live theme switch to Light applied",*switchedToLight && !tokens().dark ) ;
		shot( "19-light-download" ) ;

		auto combo = window->findChild< QComboBox * >( "comboBoxConfigureDarkTheme" ) ;

		if( combo && *initialThemeIndex >= 0 ){

			combo->setCurrentIndex( *initialThemeIndex ) ;
		}
	} ) ;
	add( [](){ QApplication::quit() ; } ) ;

	auto index = std::make_shared< size_t >( 0 ) ;
	auto timer = new QTimer( window ) ;

	timer->setInterval( 700 ) ;

	QObject::connect( timer,&QTimer::timeout,window,[ steps,index ](){

		if( *index < steps->size() ){

			( *steps )[ ( *index )++ ]() ;
		}
	} ) ;

	QTimer::singleShot( 2500,timer,[ timer ](){ timer->start() ; } ) ;
}
}
