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

#include "library.h"
#include "tableWidget.h"
#include "mainwindow.h"
#include "modern/theme.h"
#include "modern/widgets.h"

#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QFileInfo>
#include <QPointer>
#include <QShortcut>
#include <QVariant>

namespace
{
	bool pathsEqual( const QString& a,const QString& b )
	{
		const auto ca = QDir::cleanPath( a ) ;
		const auto cb = QDir::cleanPath( b ) ;
#ifdef Q_OS_WIN
		return ca.compare( cb,Qt::CaseInsensitive ) == 0 ;
#else
		return ca == cb ;
#endif
	}

	bool isWithinRoot( const QString& path,const QString& root )
	{
		const auto cp = QDir::cleanPath( path ) ;
		const auto cr = QDir::cleanPath( root ) ;

		if( pathsEqual( cp,cr ) ){

			return true ;
		}

		const QString prefix = cr.endsWith( QLatin1Char( '/' ) ) ? cr : ( cr + QLatin1Char( '/' ) ) ;
#ifdef Q_OS_WIN
		return cp.startsWith( prefix,Qt::CaseInsensitive ) ;
#else
		return cp.startsWith( prefix ) ;
#endif
	}
}

library::library( const Context& ctx ) :
	m_ctx( ctx ),
	m_settings( m_ctx.Settings() ),
	m_ui( m_ctx.Ui() ),
	m_table( *m_ui.tableWidgetLibrary,0,m_ctx.mainWidget().font() ),
	m_downloadFolder( QDir::fromNativeSeparators( m_settings.downloadFolder() ) ),
	m_currentPath( m_downloadFolder ),
	m_folderIcon( m_settings.getIcon( "folder" ).pixmap( 30,40 ) ),
	m_videoIcon( m_settings.getIcon( "video" ).pixmap( 30,40 ) )
{
	qRegisterMetaType< directoryEntries::iter >() ;

	this->setRenameUiVisible( false ) ;

	connect( m_ui.pbLibraryCancel,&QPushButton::clicked,[ this ](){

		m_continue = false ;
	} ) ;

	connect( m_ui.pbLibraryCancelRename,&QPushButton::clicked,[ this ](){

		this->setRenameUiVisible( false ) ;
	} ) ;

	connect( m_ui.pbLibrarySetNewFileName,&QPushButton::clicked,[ this ](){

		this->setRenameUiVisible( false ) ;

		auto m = m_ui.pbLibrarySetNewFileName->objectName() ;

		if( m == "Rename" ){

			this->renameFile( m_table.currentRow() ) ;

		}else if( m == "Delete" ){

			this->deleteEntry( m_table.currentRow() ) ;

		}else if( m == "DeleteAll" ){

			this->deleteAll() ;

		}else if( m == "DeleteSelectedItems" ){

			m_continue = true ;

			this->disableAll() ;

			m_ui.pbLibraryCancel->setEnabled( true ) ;

			this->deleteEntries( m_table.selectedRows() ) ;
		}
	} ) ;

	connect( this,&library::addEntrySignal,this,&library::addEntrySlot,Qt::QueuedConnection ) ;

	m_table.setUpHeaderMenu( [ this ]( int column ){

		this->arrangeEntries( column ) ;
	} ) ;

	/*
	connect( m_ui.cbLibraryTabEnable,&QCheckBox::clicked,[ this ]( bool e ){

		if( e ){

			this->enableAll() ;
			this->showContents( m_currentPath ) ;
		}else{
			m_table.clear() ;
			this->disableAll() ;
			m_ui.pbLibraryQuit->setEnabled( true ) ;
			m_ui.pbLibraryDowloadFolder->setEnabled( true ) ;
		}
	} ) ;
	*/

	auto cc = &QTableWidget::currentItemChanged ;

	m_table.connect( cc,[ this ]( QTableWidgetItem * c,QTableWidgetItem * p ){

		this->setRenameUiVisible( false ) ;

		m_table.selectRow( c,p,1 ) ;
	} ) ;

	m_table.connect( &QTableWidget::itemSelectionChanged,[ this ](){

		this->setRenameUiVisible( false ) ;
	} ) ;

	m_table.connect( &QTableWidget::customContextMenuRequested,this,&library::cxMenuRequested ) ;

	connect( m_ui.pbLibraryQuit,&QPushButton::clicked,[ this ](){

		m_ctx.mainWindow().quitApp() ;
	} ) ;

	connect( m_ui.pbLibraryDowloadFolder,&QPushButton::clicked,[ this ](){

		utility::openDownloadFolderPath( m_currentPath ) ;
	} ) ;

	connect( m_ui.pbLibraryHome,&QPushButton::clicked,[ this ](){

		auto m = m_settings.downloadFolder() ;

		m_downloadFolder = QDir::fromNativeSeparators( m ) ;

		if( m_downloadFolder != m_currentPath ){

			m_currentPath = m_downloadFolder ;

			this->updateNavButtons() ;
			this->showContents( m_currentPath ) ;
		}else{
			this->updateNavButtons() ;
		}
	} ) ;

	connect( m_ui.pbLibraryUp,&QPushButton::clicked,[ this ](){

		this->moveUp() ;
	} ) ;

	connect( m_ui.pbLibraryRefresh,&QPushButton::clicked,[ this ](){

		this->showContents( m_currentPath ) ;
	} ) ;

	m_table.connect( &QTableWidget::cellDoubleClicked,[ this ]( int row,int column ){

		Q_UNUSED( column )

		if( row < 0 || row >= m_table.rowCount() ){

			return ;
		}

		auto s = m_table.item( row,1 ).text() ;

		if( m_table.stuffAt( row ) == directoryEntries::ICON::FOLDER ){

			m_currentPath = QDir( m_currentPath ).filePath( s ) ;

			this->updateNavButtons() ;
			this->showContents( m_currentPath ) ;
		}else{
			m_ctx.Engines().openUrls( QDir( m_currentPath ).filePath( s ) ) ;
		}
	} ) ;

	auto bindKey = [ this ]( const QKeySequence& key,std::function< void() > fn ){

		auto sc = new QShortcut( key,m_ui.tableWidgetLibrary ) ;
		sc->setContext( Qt::WidgetShortcut ) ;
		connect( sc,&QShortcut::activated,this,std::move( fn ) ) ;
	} ;

	bindKey( QKeySequence( Qt::Key_F2 ),[ this ](){ this->promptRenameSelected() ; } ) ;
	bindKey( QKeySequence( Qt::Key_Delete ),[ this ](){ this->keyPressed( utility::mainWindowKeyCombo::CTRL_D ) ; } ) ;
	bindKey( QKeySequence( Qt::Key_Backspace ),[ this ](){ this->moveUp() ; } ) ;
	bindKey( QKeySequence( Qt::Key_Return ),[ this ](){ this->openSelected() ; } ) ;
	bindKey( QKeySequence( Qt::Key_Enter ),[ this ](){ this->openSelected() ; } ) ;

	auto f5 = new QShortcut( QKeySequence( Qt::Key_F5 ),m_ui.tabLibrary ) ;
	f5->setContext( Qt::WidgetWithChildrenShortcut ) ;
	connect( f5,&QShortcut::activated,this,[ this ](){

		if( m_ui.pbLibraryRefresh->isEnabled() ){

			this->showContents( m_currentPath ) ;
		}
	} ) ;

	auto altUp = new QShortcut( QKeySequence( "Alt+Up" ),m_ui.tabLibrary ) ;
	altUp->setContext( Qt::WidgetWithChildrenShortcut ) ;
	connect( altUp,&QShortcut::activated,this,[ this ](){

		if( m_ui.pbLibraryUp->isEnabled() ){

			this->moveUp() ;
		}
	} ) ;

	modern::onThemeChanged( this,[ this ](){

		m_folderIcon = m_settings.getIcon( "folder" ).pixmap( 30,40 ) ;
		m_videoIcon  = m_settings.getIcon( "video" ).pixmap( 30,40 ) ;

		for( int row = 0 ; row < m_table.rowCount() ; row++ ){

			auto * label = qobject_cast< QLabel * >( m_table.get().cellWidget( row,0 ) ) ;

			if( label ){

				if( m_table.stuffAt( row ) == directoryEntries::ICON::FOLDER ){

					label->setPixmap( m_folderIcon ) ;
				}else{
					label->setPixmap( m_videoIcon ) ;
				}
			}
		}
	} ) ;
}

void library::updateNavButtons()
{
	const bool inSubfolder = !pathsEqual( m_currentPath,m_downloadFolder ) ;
	m_ui.pbLibraryUp->setEnabled( inSubfolder ) ;
	m_ui.pbLibraryHome->setEnabled( inSubfolder ) ;
}

void library::moveUp()
{
	const auto current = QDir::cleanPath( m_currentPath ) ;
	const auto root = QDir::cleanPath( m_downloadFolder ) ;

	if( !pathsEqual( current,root ) && isWithinRoot( current,root ) ){

		QDir dir( current ) ;

		if( dir.cdUp() && isWithinRoot( dir.path(),root ) ){

			m_currentPath = dir.path() ;
			this->updateNavButtons() ;
			this->showContents( m_currentPath ) ;
		}
	}
}

void library::init_done()
{
	if( m_settings.enableLibraryTab() ){

		this->enableAll() ;
	}else{
		this->disableAll() ;
		m_ui.pbLibraryQuit->setEnabled( true ) ;
		m_ui.pbLibraryDowloadFolder->setEnabled( true ) ;
	}
}

void library::resetMenu()
{
}

void library::exiting()
{
}

void library::retranslateUi()
{
}

void library::tabEntered()
{
	if( !m_settings.enableLibraryTab() ){

		return ;
	}

	auto configured = QDir::fromNativeSeparators( m_settings.downloadFolder() ) ;

	if( !pathsEqual( configured,m_downloadFolder ) ){

		if( pathsEqual( m_currentPath,m_downloadFolder ) ){

			m_currentPath = configured ;
		}

		m_downloadFolder = configured ;
		this->updateNavButtons() ;
	}

	auto mtime = QFileInfo( m_currentPath ).lastModified() ;

	if( m_table.rowCount() == 0 || m_lastLoadedPath != m_currentPath || mtime != m_lastFolderMtime ){

		this->showContents( m_currentPath ) ;
	}
}

void library::tabExited()
{
	m_continue = false ;
	m_generation++ ;
}

void library::openSelected()
{
	auto row = m_table.currentRow() ;

	if( row < 0 || row >= m_table.rowCount() || m_table.get().isRowHidden( row ) ){

		return ;
	}

	auto s = m_table.item( row,1 ).text() ;

	if( m_table.stuffAt( row ) == directoryEntries::ICON::FOLDER ){

		m_currentPath = QDir( m_currentPath ).filePath( s ) ;

		this->updateNavButtons() ;
		this->showContents( m_currentPath ) ;
	}else{
		m_ctx.Engines().openUrls( QDir( m_currentPath ).filePath( s ) ) ;
	}
}

void library::promptRenameSelected()
{
	auto row = m_table.currentRow() ;

	if( row < 0 || row >= m_table.rowCount() || m_table.get().isRowHidden( row ) || this->hasMultipleSelections() ){

		return ;
	}

	if( m_table.stuffAt( row ) == directoryEntries::ICON::FILE ){

		m_ui.labelLibrarySetNewFileName->setText( tr( "Rename File To Below Text" ) ) ;
	}else{
		m_ui.labelLibrarySetNewFileName->setText( tr( "Rename Folder To Below Text" ) ) ;
	}

	m_ui.pbLibrarySetNewFileName->setObjectName( "Rename" ) ;
	m_ui.pbLibrarySetNewFileName->setText( tr( "Rename" ) ) ;
	m_ui.pbLibraryCancelRename->setText( tr( "Cancel" ) ) ;

	auto name = m_table.item( row,1 ).text() ;

	m_ui.plainTextLibrarySetNewName->setPlainText( name ) ;
	m_ui.plainTextLibrarySetNewName->moveCursor( QTextCursor::End ) ;
	m_ui.plainTextLibrarySetNewName->setReadOnly( false ) ;
	m_ui.plainTextLibrarySetNewName->setFocus() ;

	this->setRenameUiVisible( true ) ;
}

void library::textAlignmentChanged( Qt::LayoutDirection )
{
}

bool library::hasMultipleSelections()
{
	int multipleSelections = 0 ;

	for( int row = 0 ; row < m_table.rowCount() ; row++ ){

		if( m_table.isSelected( row ) ){

			multipleSelections++ ;
		}
	}

	return multipleSelections > 1 ;
}

bool library::deletePath( const QString& m )
{
	if( !m_continue ){

		return true ;
	}

	QFileInfo mm( m ) ;

#ifdef Q_OS_WIN
	// On Windows, directory symlinks and NTFS junctions are directories and require RemoveDirectoryW
	if( mm.isDir() ){

		directoryManager::removeDirectory( m,m_continue ) ;
	}else{
		QFile::remove( m ) ;
	}
#else
	if( mm.isSymLink() ){

		QFile::remove( m ) ;

	}else if( mm.isDir() ){

		directoryManager::removeDirectory( m,m_continue ) ;
	}else{
		QFile::remove( m ) ;
	}
#endif

	mm.refresh() ;

	return mm.exists() ;
}

void library::deleteEntries( library::iter items )
{
	if( items.empty() || !m_continue ){

		return this->enableAll() ;
	}

	auto row = items.next() ;

	if( row < 0 || row >= m_table.rowCount() ){

		return this->deleteEntries( items.move() ) ;
	}

	auto fullPath = QDir( m_currentPath ).filePath( m_table.item( row,1 ).text() ) ;

	class meaw
	{
	public:
		meaw( library * lib,library::iter items,int row,QString path ) :
			m_parent( lib ),
			m_items( items.move() ),
			m_row( row ),
			m_path( std::move( path ) )
		{
		}
		bool bg()
		{
			std::atomic_bool keepGoing( true ) ;
			QFileInfo mm( m_path ) ;

#ifdef Q_OS_WIN
			// On Windows, directory symlinks and NTFS junctions are directories and require RemoveDirectoryW
			if( mm.isDir() ){

				directoryManager::removeDirectory( m_path,keepGoing ) ;
			}else{
				QFile::remove( m_path ) ;
			}
#else
			if( mm.isSymLink() ){

				QFile::remove( m_path ) ;

			}else if( mm.isDir() ){

				directoryManager::removeDirectory( m_path,keepGoing ) ;
			}else{
				QFile::remove( m_path ) ;
			}
#endif
			mm.refresh() ;

			return mm.exists() ;
		}
		void fg( bool s )
		{
			if( !m_parent ){

				return ;
			}

			if( !s ){

				m_parent->m_table.removeRow( m_row ) ;
			}

			m_parent->deleteEntries( m_items.move() ) ;
		}
	private:
		QPointer< library > m_parent ;
		library::iter m_items ;
		int m_row ;
		QString m_path ;
	} ;

	utils::qthread::run( meaw( this,items.move(),row,std::move( fullPath ) ) ) ;
}

void library::setRenameUiVisible( bool e )
{
	m_ui.labelLibrarySetNewFileName->setVisible( e ) ;
	m_ui.pbLibraryCancelRename->setVisible( e ) ;
	m_ui.pbLibrarySetNewFileName->setVisible( e ) ;
	m_ui.plainTextLibrarySetNewName->setVisible( e ) ;
	m_ui.labelLibraryWidgetOverMainTable->setVisible( e ) ;
}

void library::renameFile( int row )
{
	if( row < 0 || row >= m_table.rowCount() ){

		return ;
	}

	auto nn = m_ui.plainTextLibrarySetNewName->toPlainText() ;

	auto& item = m_table.item( row,1 ) ;

	utility::rename( m_ctx,item,m_currentPath,nn,item.text() ) ;
}

void library::keyPressed( utility::mainWindowKeyCombo m )
{
	if( m == utility::mainWindowKeyCombo::CTRL_D ){

		if( m_table.selectedRows().empty() ){

			return ;
		}

		auto a = tr( "Are You Sure You Want To Delete Selected Items?" ) ;

		m_ui.labelLibrarySetNewFileName->setText( a ) ;

		m_ui.pbLibrarySetNewFileName->setObjectName( "DeleteSelectedItems" ) ;

		m_ui.pbLibrarySetNewFileName->setText( tr( "Yes" ) ) ;

		m_ui.pbLibraryCancelRename->setText( tr( "No" ) ) ;

		this->setRenameUiVisible( true ) ;

		m_ui.plainTextLibrarySetNewName->setVisible( false ) ;
	}else{
		utility::keyPressed( m_table,m ) ;
	}
}

void library::deleteEntry( int row )
{
	if( row < 0 || row >= m_table.rowCount() ){

		return ;
	}

	if( m_table.isSelected( row ) ){

		m_continue = true ;

		this->disableAll() ;

		m_ui.pbLibraryCancel->setEnabled( true ) ;

		this->deleteEntries( row ) ;
	}
}

void library::deleteAll()
{
	m_continue = true ;

	this->disableAll() ;

	m_ui.pbLibraryCancel->setEnabled( true ) ;

	class meaw
	{
	public:
		meaw( library * lib,QString path ) :
			m_parent( lib ),
			m_path( std::move( path ) )
		{
		}
		void bg()
		{
			std::atomic_bool keepGoing( true ) ;
			directoryManager::removeDirectoryContents( m_path,keepGoing ) ;
		}
		void fg()
		{
			if( m_parent ){

				m_parent->showContents( m_path ) ;
			}
		}
	private:
		QPointer< library > m_parent ;
		QString m_path ;
	} ;

	utils::qthread::run( meaw( this,m_currentPath ) ) ;
}

void library::enableAll()
{
	m_table.setEnabled( true ) ;
	m_ui.pbLibraryQuit->setEnabled( true ) ;
	m_ui.pbLibraryCancel->setEnabled( true ) ;
	m_ui.pbLibraryDowloadFolder->setEnabled( true ) ;
	m_ui.pbLibraryRefresh->setEnabled( true ) ;
	this->updateNavButtons() ;
}

void library::disableAll()
{
	m_table.setEnabled( false ) ;
	m_ui.pbLibraryQuit->setEnabled( false ) ;
	m_ui.pbLibraryCancel->setEnabled( false ) ;
	m_ui.pbLibraryHome->setEnabled( false ) ;
	m_ui.pbLibraryDowloadFolder->setEnabled( false ) ;
	m_ui.pbLibraryRefresh->setEnabled( false ) ;
	m_ui.pbLibraryUp->setEnabled( false ) ;
}

void library::addItem( const directoryEntries::iter& s )
{
	auto icon = s.icon() ;

	auto row = m_table.addRow( icon ) ;

	auto label = new QLabel() ;

	if( icon == directoryEntries::ICON::FILE ){

		label->setPixmap( m_videoIcon ) ;
	}else{
		label->setPixmap( m_folderIcon ) ;
	}

	label->setAlignment( Qt::AlignCenter ) ;

	m_table.get().setCellWidget( row,0,label ) ;

	auto& item = m_table.item( row,1 ) ;

	item.setText( s.value() ) ;
	item.setTextAlignment( Qt::AlignCenter ) ;
	item.setFont( m_ctx.mainWidget().font() ) ;

	const bool isFolder = s.isFolder() ;

	item.setData( modern::SizeRole,QVariant::fromValue( static_cast< qlonglong >( s.size() ) ) ) ;
	item.setData( modern::DateRole,QVariant::fromValue( static_cast< qlonglong >( s.modifiedSecs() ) ) ) ;
	item.setData( modern::IsFolderRole,isFolder ) ;

	int mediaKind = 0 ;

	if( isFolder ){

		mediaKind = 3 ;
	}else{
		const auto ext = QFileInfo( s.value() ).suffix().toLower() ;

		if( ext == QLatin1String( "mp4" ) || ext == QLatin1String( "mkv" ) ||
		    ext == QLatin1String( "webm" ) || ext == QLatin1String( "mov" ) ||
		    ext == QLatin1String( "avi" ) || ext == QLatin1String( "flv" ) ||
		    ext == QLatin1String( "m4v" ) || ext == QLatin1String( "ts" ) ||
		    ext == QLatin1String( "wmv" ) ){

			mediaKind = 1 ;
		}else if( ext == QLatin1String( "mp3" ) || ext == QLatin1String( "m4a" ) ||
			  ext == QLatin1String( "opus" ) || ext == QLatin1String( "ogg" ) ||
			  ext == QLatin1String( "flac" ) || ext == QLatin1String( "wav" ) ||
			  ext == QLatin1String( "aac" ) || ext == QLatin1String( "wma" ) ){

			mediaKind = 2 ;
		}
	}

	item.setData( modern::MediaKindRole,mediaKind ) ;
}

void library::addEntrySlot( const directoryEntries::iter& s,quint64 gen )
{
	if( gen != m_generation ){

		return ;
	}

	if( s.hasNext() && m_continue ){

		this->addItem( s ) ;

		m_table.setLastRow() ;

		emit this->addEntrySignal( s.next(),gen ) ;
	}else{
		m_table.setLastRow() ;

		this->enableAll() ;
	}
}

void library::cxMenuRequested( QPoint )
{
	auto row = m_table.currentRow() ;

	if( row == -1 ){

		return ;
	}

	QMenu m ;

	auto hasMultipleSelections = this->hasMultipleSelections() ;

	const auto fullPath = QDir( m_currentPath ).filePath( m_table.item( row,1 ).text() ) ;

	auto openAc = m.addAction( tr( "Open" ) ) ;

	openAc->setEnabled( !hasMultipleSelections ) ;

	connect( openAc,&QAction::triggered,[ this ](){

		this->openSelected() ;
	} ) ;

	auto revealAc = m.addAction( tr( "Show in Folder" ) ) ;

	revealAc->setEnabled( !hasMultipleSelections ) ;

	connect( revealAc,&QAction::triggered,[ fullPath ](){

		modern::revealInExplorer( fullPath ) ;
	} ) ;

	auto copyAc = m.addAction( tr( "Copy Path" ) ) ;

	copyAc->setEnabled( !hasMultipleSelections ) ;

	connect( copyAc,&QAction::triggered,[ this,fullPath ](){

		if( auto * cb = QApplication::clipboard() ){

			cb->setText( QDir::toNativeSeparators( fullPath ) ) ;
			modern::toast( tr( "Path copied" ) ) ;
		}
	} ) ;

	m.addSeparator() ;

	connect( m.addAction( tr( "Delete" ) ),&QAction::triggered,[ this,row,hasMultipleSelections ](){

		if( hasMultipleSelections ){

			m_ui.pbLibrarySetNewFileName->setObjectName( "DeleteSelectedItems" ) ;

			auto a = tr( "Are You Sure You Want To Delete Selected Items?" ) ;

			m_ui.labelLibrarySetNewFileName->setText( a ) ;

			this->setRenameUiVisible( true ) ;

			m_ui.plainTextLibrarySetNewName->setVisible( false ) ;
		}else{
			if( m_table.stuffAt( row ) == directoryEntries::ICON::FILE ){

				auto a = tr( "Are You Sure You Want To Delete Below File?" ) ;

				m_ui.labelLibrarySetNewFileName->setText( a ) ;
			}else{
				auto a = tr( "Are You Sure You Want To Delete Below Folder?" ) ;

				m_ui.labelLibrarySetNewFileName->setText( a ) ;
			}

			m_ui.pbLibrarySetNewFileName->setObjectName( "Delete" ) ;

			auto m = m_table.item( row,1 ).text() ;

			m_ui.plainTextLibrarySetNewName->setPlainText( m ) ;

			m_ui.plainTextLibrarySetNewName->setReadOnly( true ) ;

			this->setRenameUiVisible( true ) ;
		}

		m_ui.pbLibrarySetNewFileName->setText( tr( "Yes" ) ) ;

		m_ui.pbLibraryCancelRename->setText( tr( "No" ) ) ;
	} ) ;

	auto ac = m.addAction( tr( "Delete All" ) ) ;

	ac->setEnabled( !hasMultipleSelections ) ;

	connect( ac,&QAction::triggered,[ this ](){

		auto a = tr( "Are You Sure You Want To Delete All Files And Folders?" ) ;

		m_ui.labelLibrarySetNewFileName->setText( a ) ;

		m_ui.pbLibrarySetNewFileName->setObjectName( "DeleteAll" ) ;

		m_ui.pbLibrarySetNewFileName->setText( tr( "Yes" ) ) ;

		m_ui.pbLibraryCancelRename->setText( tr( "No" ) ) ;

		this->setRenameUiVisible( true ) ;

		m_ui.plainTextLibrarySetNewName->setVisible( false ) ;
	} ) ;

	ac = m.addAction( tr( "Rename" ) ) ;

	ac->setEnabled( !hasMultipleSelections ) ;

	connect( ac,&QAction::triggered,[ this,row ](){

		if( m_table.stuffAt( row ) == directoryEntries::ICON::FILE ){

			auto a = tr( "Rename File To Below Text" ) ;

			m_ui.labelLibrarySetNewFileName->setText( a ) ;
		}else{
			auto a = tr( "Rename Folder To Below Text" ) ;

			m_ui.labelLibrarySetNewFileName->setText( a ) ;
		}

		m_ui.pbLibrarySetNewFileName->setObjectName( "Rename" ) ;

		m_ui.pbLibrarySetNewFileName->setText( tr( "Rename" ) ) ;

		m_ui.pbLibraryCancelRename->setText( tr( "Cancel" ) ) ;

		auto m = m_table.item( row,1 ).text() ;

		m_ui.plainTextLibrarySetNewName->setPlainText( m ) ;

		m_ui.plainTextLibrarySetNewName->moveCursor( QTextCursor::End ) ;

		m_ui.plainTextLibrarySetNewName->setReadOnly( false ) ;

		m_ui.plainTextLibrarySetNewName->setFocus() ;

		this->setRenameUiVisible( true ) ;
	} ) ;

	m.exec( QCursor::pos() ) ;
}

void library::arrangeAndShow( quint64 gen )
{
	if( gen != m_generation ){

		return ;
	}

	m_lastLoadedPath = m_currentPath ;
	m_lastFolderMtime = QFileInfo( m_currentPath ).lastModified() ;
	m_totalBytes = m_directoryEntries.totalFileBytes() ;

	if( m_settings.libraryArrangeAscending() ){

		if( m_settings.libraryArrangeBySize() ){

			m_directoryEntries.sortBySizeAscending() ;
		}else if( m_settings.libraryArrangeByDate() ){

			m_directoryEntries.sortByDateAscending() ;
		}else{
			m_directoryEntries.sortByNameAscending() ;
		}
	}else{
		if( m_settings.libraryArrangeBySize() ){

			m_directoryEntries.sortBySizeDescending() ;
		}else if( m_settings.libraryArrangeByDate() ){

			m_directoryEntries.sortByDateDescending() ;
		}else{
			m_directoryEntries.sortByNameDescending() ;
		}
	}

	m_table.clear() ;

	m_directoryEntries.join( m_settings.libraryShowFolderFirst() ) ;

	this->addEntrySlot( m_directoryEntries.Iter(),gen ) ;
}

namespace Library
{
	static void set_option( QMenu& m,const QString& tr,const QString& utr,bool o )
	{
		auto ac = m.addAction( tr ) ;
		ac->setObjectName( utr ) ;
		ac->setCheckable( true ) ;
		ac->setChecked( o ) ;
		m.addAction( ac ) ;
	}
}

void library::arrangeEntries( int )
{
	QMenu m ;

	auto a = m_settings.libraryShowFolderFirst() ;

	Library::set_option( m,QObject::tr( "Show Folders First" ),"Show Folders First",a ) ;

	a = m_settings.libraryArrangeAscending() ;

	Library::set_option( m,QObject::tr( "Arrange In Ascending Order" ),"Arrange In Ascending Order",a ) ;

	const bool bySize = m_settings.libraryArrangeBySize() ;
	const bool byDate = !bySize && m_settings.libraryArrangeByDate() ;
	const bool byName = !bySize && !byDate ;

	Library::set_option( m,QObject::tr( "Arrange By Date" ),"Arrange By Date",byDate ) ;

	Library::set_option( m,QObject::tr( "Arrange By Name" ),"Arrange By Name",byName ) ;

	Library::set_option( m,QObject::tr( "Arrange By Size" ),"Arrange By Size",bySize ) ;

	QObject::connect( &m,&QMenu::triggered,[ this ]( QAction * ac ){

		auto e = ac->objectName() ;

		auto checked = ac->isChecked() ;

		if( e == "Show Folders First" ){

			m_settings.setLibraryShowFolderFirst( checked ) ;

		}else if( e == "Arrange In Ascending Order" ){

			m_settings.setLibraryArrangeAscending( checked ) ;

		}else if( e == "Arrange By Date" ){

			m_settings.setLibraryArrangeByDate( true ) ;
			m_settings.setLibraryArrangeBySize( false ) ;

		}else if( e == "Arrange By Name" ){

			m_settings.setLibraryArrangeByDate( false ) ;
			m_settings.setLibraryArrangeBySize( false ) ;

		}else if( e == "Arrange By Size" ){

			m_settings.setLibraryArrangeBySize( true ) ;
			m_settings.setLibraryArrangeByDate( false ) ;
		}

		this->disableAll() ;

		m_ui.pbLibraryCancel->setEnabled( true ) ;

		m_continue = true ;

		this->arrangeAndShow( ++m_generation ) ;
	} ) ;

	m.exec( QCursor::pos() ) ;
}

QString library::currentPath() const
{
	return m_currentPath ;
}

QString library::rootPath() const
{
	return m_downloadFolder ;
}

qint64 library::totalBytes() const
{
	return m_totalBytes ;
}

void library::navigateTo( const QString& path )
{
	const QFileInfo info( path ) ;

	if( !info.exists() || !info.isDir() ){

		return ;
	}

	m_currentPath = QDir::cleanPath( info.absoluteFilePath() ) ;
	this->updateNavButtons() ;
	this->showContents( m_currentPath ) ;
}

void library::setSortOptions( int mode,bool ascending,bool foldersFirst )
{
	m_settings.setLibraryShowFolderFirst( foldersFirst ) ;
	m_settings.setLibraryArrangeAscending( ascending ) ;

	if( mode == 2 ){

		m_settings.setLibraryArrangeBySize( true ) ;
		m_settings.setLibraryArrangeByDate( false ) ;
	}else if( mode == 0 ){

		m_settings.setLibraryArrangeBySize( false ) ;
		m_settings.setLibraryArrangeByDate( true ) ;
	}else{
		m_settings.setLibraryArrangeBySize( false ) ;
		m_settings.setLibraryArrangeByDate( false ) ;
	}

	this->disableAll() ;

	m_ui.pbLibraryCancel->setEnabled( true ) ;

	m_continue = true ;

	this->arrangeAndShow( ++m_generation ) ;
}

void library::getSortOptions( int& mode,bool& ascending,bool& foldersFirst ) const
{
	foldersFirst = m_settings.libraryShowFolderFirst() ;
	ascending    = m_settings.libraryArrangeAscending() ;

	if( m_settings.libraryArrangeBySize() ){

		mode = 2 ;
	}else if( m_settings.libraryArrangeByDate() ){

		mode = 0 ;
	}else{
		mode = 1 ;
	}
}

void library::showContents( const QString& path )
{
	this->setRenameUiVisible( false ) ;

	m_table.get().setHorizontalHeaderItem( 1,new QTableWidgetItem( m_currentPath ) ) ;

	this->disableAll() ;

	m_ui.pbLibraryCancel->setEnabled( true ) ;

	m_continue = true ;
	const auto gen = ++m_generation ;

	class meaw
	{
	public:
		meaw( library * lib,const QString& path,quint64 gen ) :
			m_parent( lib ),
			m_path( path ),
			m_gen( gen )
		{
		}
		directoryEntries bg()
		{
			std::atomic_bool keepGoing( true ) ;
			return directoryManager::readAll( m_path,keepGoing ) ;
		}
		void fg( directoryEntries entries )
		{
			if( m_parent && m_parent->m_generation == m_gen && m_parent->m_continue ){

				m_parent->m_directoryEntries = std::move( entries ) ;
				m_parent->arrangeAndShow( m_gen ) ;
			}else if( m_parent && m_parent->m_generation == m_gen ){

				m_parent->enableAll() ;
			}
		}
	private:
		QPointer< library > m_parent ;
		QString m_path ;
		quint64 m_gen ;
	} ;

	utils::qthread::run( meaw( this,path,gen ) ) ;
}
